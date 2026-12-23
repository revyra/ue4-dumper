{
  description = "A C++ project";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs =
    { nixpkgs, ... }:
    let
      inherit (nixpkgs) lib;

      # The NDK is under the license of the Android SDK. Setting this to true
      # accepts it and adds the shell `android`.
      acceptAndroidLicense = false;

      # The hosts, and the platform that each of them is. nixpkgs no longer runs
      # on Intel Macs, which remain a target: `macos-x64`.
      hosts = {
        aarch64-darwin = "macos-arm64";
        aarch64-linux = "linux-arm64";
        x86_64-linux = "linux-x64";
      };

      # The release of Clang, LLD, and the runtimes. The libraries for Windows in
      # build/nix/platforms.nix are of the same one, so raise both together.
      llvmOf = packages: packages.llvmPackages_23;

      perHost = lib.mapAttrs (
        host: native:
        let
          pkgs = nixpkgs.legacyPackages.${host};
          llvm = llvmOf pkgs;

          platforms = import ./build/nix/platforms.nix {
            inherit
              lib
              llvmOf
              nixpkgs
              pkgs
              ;
          };

          # The directory that build/cmake/toolchain.cmake finds the platforms in.
          platformsWhere =
            predicate: pkgs.linkFarm "platforms" (lib.filterAttrs (name: _: predicate name) platforms);

          isStatic = lib.hasSuffix "-static";

          # Clang comes without the wrapper of nixpkgs, which adds flags that no
          # file of the project shows.
          tools = map lib.getBin [
            llvm.clang-unwrapped
            llvm.lld
            llvm.llvm
            pkgs.cmake
            pkgs.ninja
          ];

          shell =
            arguments:
            pkgs.mkShellNoCC (
              {
                # The debugger of a Mac is the one that Apple signed.
                packages = tools ++ [ pkgs.doctest ] ++ lib.optional pkgs.stdenv.hostPlatform.isLinux llvm.lldb;
              }
              // arguments
            );

          package =
            {
              preset,
              platform,
              tested,
            }:
            pkgs.stdenvNoCC.mkDerivation {
              name = "dumper";

              src = lib.fileset.toSource {
                root = ./.;
                fileset = lib.fileset.unions [
                  ./.clang-format
                  ./CMakeLists.txt
                  ./CMakePresets.json
                  ./apps
                  ./build/cmake
                  ./include
                  ./src
                  ./tests
                ];
              };

              nativeBuildInputs = tools;
              nativeCheckInputs = [ pkgs.doctest ];
              PLATFORMS = platformsWhere (name: name == platform);

              configurePhase = ''
                runHook preConfigure
                cmake --preset ${preset} -D BUILD_TESTING=${lib.boolToString tested} -D CMAKE_INSTALL_PREFIX="$out"
                runHook postConfigure
              '';

              buildPhase = ''
                runHook preBuild
                cmake --build --preset ${preset}
                runHook postBuild
              '';

              doCheck = tested;

              checkPhase = ''
                runHook preCheck
                ctest --preset ${preset}
                runHook postCheck
              '';

              installPhase = ''
                runHook preInstall
                cmake --install build/${preset}
                runHook postInstall
              '';

              # The linker wrote what ships. Nothing patches or strips it again.
              dontFixup = true;
            };

          nativePackage = package {
            preset = "release";
            platform = native;
            tested = true;
          };
        in
        {
          checks.default = nativePackage;

          devShells = {
            default = shell { PLATFORMS = platformsWhere (name: name == native); };
            cross = shell { PLATFORMS = platformsWhere (name: !isStatic name); };

            # The first entry builds libc++ for musl, which takes minutes, so the
            # other shells do without it.
            static = shell { PLATFORMS = platformsWhere isStatic; };
          }
          // lib.optionalAttrs acceptAndroidLicense {
            android =
              let
                inherit
                  (import nixpkgs {
                    system = host;

                    config = {
                      allowUnfree = true;
                      android_sdk.accept_license = true;
                    };
                  })
                  androidenv
                  ;

                inherit (androidenv.composeAndroidPackages { includeNDK = true; }) ndk-bundle;
              in
              shell { ANDROID_NDK_ROOT = "${ndk-bundle}/libexec/android-sdk/ndk-bundle"; };
          };

          formatter = pkgs.nixfmt-tree;

          packages =
            lib.mapAttrs (
              name: _:
              package {
                preset = name;
                platform = name;
                tested = false;
              }
            ) platforms
            // {
              default = nativePackage;
            };
        }
      ) hosts;

      output = name: lib.mapAttrs (_: outputs: outputs.${name}) perHost;
    in
    lib.genAttrs [ "checks" "devShells" "formatter" "packages" ] output;
}
