# dumper

A C++23 library that the loader of macOS inserts into a process. The flake brings the toolchain: Clang, LLD, the tools of LLVM, CMake, Ninja, and a sysroot for each platform. The same toolchain builds for Linux and Windows, on a Mac or on Linux, but the sources are written for macOS alone.

## Layout

| Path | Holds |
|---|---|
| `src/bootstrap/` | The library and its entry: the initializer that runs when a process loads it |
| `include/` | The headers of `core` that the layer above it may use |
| `src/core/` | The logic of the project |
| `src/sdk/` | What is foreign: formats, offsets, and the calls of the system |
| `src/utils/` | Pieces that know nothing of the project |
| `tests/` | The tests, and in `tests/host/` the process that they load the library into |
| `build/cmake/`, `build/nix/` | The logic of the build |
| `build/<preset>/` | What a preset builds. Git ignores it |

Dependencies run from `bootstrap` through `core` and `sdk` to `utils`, and never back. `target_link_libraries` declares them, and an `#include` that goes another way does not compile. A new directory below `src/` or `tests/` falls under this rule by itself. What a system alone can answer is in a file that bears its name, such as `image_head_macos.cpp`, so that no source needs an `#ifdef`.

## Build

```
nix develop
cmake --workflow --preset debug
```

The workflow configures, builds, and tests. `release`, `asan`, and `tsan` have one too. The preset `lint` runs clang-tidy with each build, by the checks of `.clang-tidy`, which clangd shows in an editor as well. An Intel Mac is another platform and needs the shell `cross`:

```
nix develop .#cross
cmake --preset macos-x64
cmake --build --preset macos-x64
```

That platform has no sanitizers and no `__builtin_available`. `nix build .#macos-x64` builds it without a shell, and `nix flake check` builds and tests the project. The presets `linux-arm64`, `linux-x64`, `windows-arm64`, and `windows-x64` configure the toolchain of their system and end with an error, because no source is written for it.

## Load

A preset leaves the library in `build/<preset>/lib/libdumper.dylib`. The loader inserts it into a program that it starts with `DYLD_INSERT_LIBRARIES`:

```
DYLD_INSERT_LIBRARIES=build/debug/lib/libdumper.dylib build/debug/bin/host
```

The test `load` does this. A program that is signed with the hardened runtime, or that System Integrity Protection covers, ignores the variable.

## Options

Each is set when a preset is configured, as in `cmake --preset release -D RTTI=OFF`.

| Option | Default | Effect |
|---|---|---|
| `EXCEPTIONS`, `RTTI` | `ON` | `OFF` compiles without them |
| `HARDEN` | `ON` | The checks of libc++, the stack protector, and on Linux those of glibc and of the loader |
| `TRIM` | `ON` | Drops unreached code, data, and symbols from what ships |
| `SANITIZE` | empty | Sanitizers, such as `address,undefined` |
| `LINK_MAP` | `OFF` | Writes `build/<preset>/<target>.map`: what the library holds, and from which archive |

`CMAKE_CXX_FLAGS` and `CMAKE_SHARED_LINKER_FLAGS` add any other flag. They come before the flags of the options, so an option turns its own flags off. CMake also has `CMAKE_INTERPROCEDURAL_OPTIMIZATION`, `CMAKE_COMPILE_WARNING_AS_ERROR`, `CMAKE_LINKER_TYPE`, and `CMAKE_OSX_DEPLOYMENT_TARGET`.
