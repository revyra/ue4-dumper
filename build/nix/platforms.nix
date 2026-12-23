# The platforms that one Clang builds for. Each is a directory with `sysroot`,
# the headers and the libraries of the system and of libc++, and `resource`, the
# headers of Clang with the runtimes of the platform.
{
  lib,
  llvmOf,
  nixpkgs,
  pkgs,
}:
let
  llvm = llvmOf pkgs;
  clang = llvm.clang-unwrapped;

  platform = name: parts: pkgs.linkFarm "platform-${name}" { inherit (parts) resource sysroot; };

  # `system` is the name under which Clang looks for the runtimes.
  resourceOf =
    system: runtimes:
    pkgs.runCommand "resource-${system}" { } ''
      mkdir -p "$out/lib"
      ln -s ${lib.getLib clang}/lib/clang/${lib.versions.major clang.version}/include "$out/include"
      ln -s ${runtimes} "$out/lib/${system}"
      ln -s ${llvm.compiler-rt}/share "$out/share"
    '';

  macos =
    name: runtimes:
    let
      sdk = pkgs.apple-sdk_27.sdkroot;
    in
    platform name {
      resource = resourceOf "darwin" runtimes;

      # nixpkgs keeps the libc++ of the SDK in a package of its own.
      sysroot = pkgs.runCommand "sysroot-macos" { } ''
        mkdir -p "$out/usr/include" "$out/usr/lib"

        ln -s ${sdk}/{SDKSettings.json,SDKSettings.plist,System} "$out"
        ln -s ${sdk}/usr/include/* ${pkgs.darwin.libcxx}/include/c++ "$out/usr/include"
        ln -s ${sdk}/usr/lib/* ${pkgs.darwin.libcxx}/lib/* "$out/usr/lib"
      '';
    };

  # The packages of the target system come from the binary cache as they are, so
  # any host can use them without building anything.
  linux =
    name: system:
    let
      target = nixpkgs.legacyPackages.${system};

      inherit (target) glibc;
      inherit (llvmOf target) compiler-rt libcxx libunwind;
    in
    platform name {
      resource = resourceOf "linux" "${compiler-rt}/lib/linux";

      # The C++ runtime is there only as archives: a distribution rarely has
      # libc++, so it goes into the program. libc++ brings its ABI library along by
      # a linker script, as it does in the NDK. The scripts of glibc name its
      # libraries by their paths in the store, which lld would look up below the
      # sysroot, so only the names are kept.
      sysroot = pkgs.runCommand "sysroot-${name}" { } ''
        mkdir -p "$out/usr/include" "$out/usr/lib"

        ln -s ${glibc.dev}/include/* ${libcxx.dev}/include/c++ "$out/usr/include"
        ln -s ${glibc.out}/lib/*.{a,o,so,so.*} "$out/usr/lib"
        ln -s ${libcxx}/lib/libc++abi.a ${libunwind}/lib/libunwind.a "$out/usr/lib"
        ln -s ${libcxx}/lib/libc++.a "$out/usr/lib/libc++_static.a"
        echo "INPUT(-lc++_static -lc++abi)" > "$out/usr/lib/libc++.a"

        grep --files-with-matches --binary-files=without-match "GNU ld script" "$out"/usr/lib/* |
          while IFS= read -r script; do
            sed --in-place "s|/nix/store/[^ ]*/||g" "$script"
          done
      '';
    };

  # A static program has musl, which is made for that: with glibc it starts at
  # 700 KiB. The binary cache has no libc++ for musl, so this one is built here,
  # from the sources of the same release.
  linuxStatic =
    name: system:
    let
      target = nixpkgs.legacyPackages.${system};
      triple = "${target.stdenv.hostPlatform.parsed.cpu.name}-unknown-linux-musl";
      resource = resourceOf "linux" "${(llvmOf target).compiler-rt}/lib/linux";
    in
    platform name {
      inherit resource;

      sysroot =
        pkgs.runCommand "sysroot-${name}"
          {
            nativeBuildInputs = map lib.getBin [
              clang
              llvm.lld
              llvm.llvm
              pkgs.cmake
              pkgs.ninja
              pkgs.python3
            ];

            # The checks of the build link with musl, so that it does not take a
            # function for granted that musl lacks. They have no unwinder yet.
            CC = "clang";
            CFLAGS = "-resource-dir=${resource}";
            CXX = "clang++";
            CXXFLAGS = "-resource-dir=${resource}";
            LDFLAGS = "-fuse-ld=lld -rtlib=compiler-rt -unwindlib=none";
          }
          ''
            mkdir -p "$out/usr/include" "$out/usr/lib"

            ln -s ${target.musl.dev}/include/* "$out/usr/include"
            ln -s ${target.musl.out}/lib/*.{a,o} "$out/usr/lib"

            # No C++ program links before libc++ is there, so CMake must not try.
            build() {
              local source=$1 tree=''${1##*/}
              shift

              cmake -G Ninja -S "$source/runtimes" -B "$tree" --no-warn-unused-cli \
                -D CMAKE_ASM_COMPILER_TARGET=${triple} \
                -D CMAKE_BUILD_TYPE=Release \
                -D CMAKE_CXX_COMPILER_TARGET=${triple} \
                -D CMAKE_CXX_COMPILER_WORKS=ON \
                -D CMAKE_C_COMPILER_TARGET=${triple} \
                -D CMAKE_INSTALL_MESSAGE=NEVER \
                -D CMAKE_INSTALL_PREFIX="$out/usr" \
                -D CMAKE_SYSROOT="$out" \
                -D CMAKE_SYSTEM_NAME=Linux \
                "$@"
              ninja -C "$tree" install
            }

            build ${llvm.libunwind.src} \
              -D LIBUNWIND_ENABLE_SHARED=OFF \
              -D LIBUNWIND_INCLUDE_TESTS=OFF \
              -D LLVM_ENABLE_RUNTIMES=libunwind

            # An exception that nobody catches is reported with its mangled name. The
            # readable one costs each program the demangler, 130 KiB.
            build ${llvm.libcxx.src} \
              -D LIBCXXABI_ENABLE_SHARED=OFF \
              -D LIBCXXABI_INCLUDE_TESTS=OFF \
              -D LIBCXXABI_NON_DEMANGLING_TERMINATE=ON \
              -D LIBCXXABI_USE_LLVM_UNWINDER=OFF \
              -D LIBCXX_ENABLE_SHARED=OFF \
              -D LIBCXX_ENABLE_STATIC_ABI_LIBRARY=ON \
              -D LIBCXX_HAS_MUSL_LIBC=ON \
              -D LIBCXX_INCLUDE_TESTS=OFF \
              -D LLVM_ENABLE_RUNTIMES="libcxx;libcxxabi"
          '';
    };

  # Only the libraries for Windows are taken from this release, and none of its
  # programs, so one archive serves every host.
  mingw = pkgs.fetchurl {
    url = "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-ubuntu-22.04-aarch64.tar.xz";
    hash = "sha256-goUEbOtfuEi8242yva7wdXJUU7EoqzOfjUSYFA3WLrU=";
  };

  windows =
    name: arch:
    let
      files = pkgs.runCommand "mingw-${name}" { } ''
        mkdir -p "$out/sysroot" "$out/runtimes"

        tar --extract --file ${mingw} --directory "$out/sysroot" --strip-components 2 --wildcards \
          "*/generic-w64-mingw32/include" "*/${arch}-w64-mingw32/lib"

        tar --extract --file ${mingw} --directory "$out/runtimes" --strip-components 6 --wildcards \
          "*/lib/clang/*/lib/windows/*-${arch}.*"
      '';
    in
    platform name {
      resource = resourceOf "windows" "${files}/runtimes";
      sysroot = "${files}/sysroot";
    };
in
{
  linux-arm64 = linux "linux-arm64" "aarch64-linux";
  linux-arm64-static = linuxStatic "linux-arm64-static" "aarch64-linux";
  linux-x64 = linux "linux-x64" "x86_64-linux";
  linux-x64-static = linuxStatic "linux-x64-static" "x86_64-linux";
  windows-arm64 = windows "windows-arm64" "aarch64";
  windows-x64 = windows "windows-x64" "x86_64";
}
# The license of the Apple SDK allows its use on Apple hardware only.
// lib.optionalAttrs pkgs.stdenv.hostPlatform.isDarwin {
  macos-arm64 = macos "macos-arm64" "${llvm.compiler-rt}/lib/darwin";

  # nixpkgs builds the runtimes for its own machine only. An Intel Mac finds the
  # helpers of the compiler in its libSystem, except the one that
  # __builtin_available calls, and it has no sanitizers.
  macos-x64 = macos "macos-x64" pkgs.emptyDirectory;
}
