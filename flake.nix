{
  description = "A reflection dumper for Unreal Engine 4.26";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs =
    { nixpkgs, ... }:
    let
      inherit (nixpkgs) lib;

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
          platformsOf = names: pkgs.linkFarm "platforms" (lib.getAttrs names platforms);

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
                  ./.clang-tidy
                  ./CMakeLists.txt
                  ./CMakePresets.json
                  ./build/cmake
                  ./src
                  ./tests
                ];
              };

              nativeBuildInputs = tools;
              nativeCheckInputs = [ pkgs.doctest ];
              PLATFORMS = platformsOf [ platform ];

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

          # What a preset builds for this machine, with its tests run.
          check =
            preset:
            package {
              inherit preset;
              platform = native;
              tested = true;
            };

          nativePackage = check "release";
        in
        {
          # A sanitizer and the linter each see what the release build does not.
          checks = {
            default = nativePackage;
          }
          // lib.genAttrs [ "asan" "tsan" "lint" ] check;

          devShells = {
            default = shell { PLATFORMS = platformsOf [ native ]; };
            cross = shell { PLATFORMS = platformsOf (lib.attrNames platforms); };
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
