# dumper

A C++23 project that one Clang builds for macOS, Linux, and Windows, on a Mac or on Linux. The flake brings the toolchain: Clang, LLD, the tools of LLVM, CMake, Ninja, and a sysroot for each platform.

## Layout

| Path | Holds |
|---|---|
| `apps/` | The programs, a directory each |
| `include/` | The headers that a program may use |
| `src/core/` | The logic of the project |
| `src/sdk/` | What is foreign: formats, offsets, and the calls of each system |
| `src/utils/` | Pieces that know nothing of the project |
| `tests/` | The tests |
| `build/cmake/`, `build/nix/` | The logic of the build |
| `build/<preset>/` | What a preset builds. Git ignores it |

Dependencies run from `apps/` through `core` and `sdk` to `utils`, and never back. `target_link_libraries` declares them, and an `#include` that goes another way does not compile. A new directory below `apps/`, `src/`, or `tests/` falls under this rule by itself. CMake picks the file of a system, such as `image_head_windows.cpp`, so that no source needs an `#ifdef`.

## Build

```
nix develop
cmake --workflow --preset debug
```

The workflow configures, builds, and tests. `release`, `asan`, and `tsan` have one too. The preset `lint` runs clang-tidy with each build, by the checks of `.clang-tidy`, which clangd shows in an editor as well. Another platform needs the shell `cross`:

```
nix develop .#cross
cmake --preset windows-x64
cmake --build --preset windows-x64
```

The platforms are `linux-arm64`, `linux-x64`, `windows-arm64`, `windows-x64`, and on a Mac `macos-arm64` and `macos-x64`. The last one has no sanitizers and no `__builtin_available`. `nix build .#windows-x64` builds a platform without a shell, and `nix flake check` builds and tests the project.

On Linux ship what the `linux-*` presets build. `debug` and `release` make programs for the machine at hand, which take their loader from the Nix store. `linux-arm64-static` and `linux-x64-static` make programs that need nothing of the distribution. They have a shell of their own, `nix develop .#static`, whose first entry takes minutes: it builds libc++ for musl, which the binary cache does not have. `android-arm64` and `android-x64` need the NDK: accept its license in `flake.nix` and enter `nix develop .#android`.

## Options

Each is set when a preset is configured, as in `cmake --preset release -D RTTI=OFF`. A changed `C_RUNTIME` needs `--fresh` as well.

| Option | Default | Effect |
|---|---|---|
| `C_RUNTIME` | `system` | `static` puts musl into the program, on Linux only. `none` leaves the C runtime out, on Linux and Windows |
| `EXCEPTIONS`, `RTTI` | `ON` | `OFF` compiles without them |
| `HARDEN` | `ON` | The checks of libc++, the stack protector, and on Linux those of glibc and of the loader |
| `TRIM` | `ON` | Drops unreached code, data, and symbols from what ships |
| `SANITIZE` | empty | Sanitizers, such as `address,undefined`. They need the C runtime of the system |
| `LINK_MAP` | `OFF` | Writes `build/<preset>/<target>.map`: what a program holds, and from which library |

`CMAKE_CXX_FLAGS` and `CMAKE_EXE_LINKER_FLAGS` add any other flag. They come before the flags of the options, so an option turns its own flags off. CMake also has `CMAKE_INTERPROCEDURAL_OPTIMIZATION`, `CMAKE_COMPILE_WARNING_AS_ERROR`, `CMAKE_LINKER_TYPE`, and `CMAKE_OSX_DEPLOYMENT_TARGET`.

## What the runtime costs

The linker takes from a runtime only what the program reaches, so its size follows from what the code uses. A program that prints one line, in KiB for x86-64:

| Printed with | Linux | Linux, `static` | Windows |
|---|---|---|---|
| `std::puts` | 4 | 9 | 9 |
| `std::to_chars` and `std::puts` | 227 | 44 | 36 |
| `std::cout` | 486 | 368 | 446 |
| `std::println` | 676 | 560 | 648 |

A static program becomes the smaller one as soon as it uses more of libc++, which is built here for it and reports an exception that nobody caught by its mangled name. Profiling and coverage need the `system` runtime. On Linux `apps/cli` needs glibc 2.34 or newer, a program with `std::println` needs 2.38, and with `static` neither needs any. With `none` a program defines its entry point, `_start` or `mainCRTStartup`, and `memcpy`, `memmove`, `memset`, `memcmp`, and `strlen`. The layers of this project then make a program of 2 to 4 KiB. `apps/cli` itself does not link that way, because it prints through the C runtime.
