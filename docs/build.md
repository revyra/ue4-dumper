# Build, tests, and sources

## Presets

```
nix develop
cmake --workflow --preset debug
```

A workflow configures, builds, and tests. `release`, `asan`, and `tsan` have one too. The preset `lint` runs clang-tidy with each build, by the checks of `.clang-tidy`, which clangd shows in an editor as well; it has no workflow, so configure it before it is built:

```
cmake --preset lint
cmake --build --preset lint
```

`nix flake check` builds and tests `release`, `asan`, `tsan`, and `lint`. An Intel Mac is another platform and needs the shell `cross`:

```
nix develop .#cross
cmake --preset macos-x64
cmake --build --preset macos-x64
```

That platform has no sanitizers and no `__builtin_available`, and the layout was read from a build for arm64 only. The presets `linux-arm64`, `linux-x64`, `windows-arm64`, and `windows-x64` configure the toolchain of their system and end with an error, because no source is written for it.

## Options

Each is set when a preset is configured, as in `cmake --preset release -D RTTI=OFF`.

| Option | Default | Effect |
|---|---|---|
| `RTTI` | `ON` | `OFF` compiles without it |
| `HARDEN` | `ON` | The checks of libc++, the stack protector, and on Linux those of glibc and of the loader |
| `TRIM` | `ON` | Drops unreached code, data, and symbols from what ships |
| `SANITIZE` | empty | Sanitizers, such as `address,undefined` |
| `LINK_MAP` | `OFF` | Writes `build/<preset>/<target>.map`: what the library holds, and from which archive |

`CMAKE_CXX_FLAGS` and `CMAKE_SHARED_LINKER_FLAGS` add any other flag. They come before the flags of the options, so an option turns its own flags off. CMake also has `CMAKE_INTERPROCEDURAL_OPTIMIZATION`, `CMAKE_COMPILE_WARNING_AS_ERROR`, `CMAKE_LINKER_TYPE`, and `CMAKE_OSX_DEPLOYMENT_TARGET`.

## Tests

The tests need no program of the engine. The unit tests read an engine that `tests/fake/` lays out in their own memory by the offsets of `src/sdk/unreal.hpp`, and the tests `load` and `unread` insert the library into `tests/host/`, which has that engine under the symbols of a real one. They tell whether the library follows the layout, and not whether the layout is that of a real program: only a run in one tells that.

## Sources

| Path | Holds |
|---|---|
| `src/bootstrap.cpp` | The entry of the library: the thread that starts when a process loads it |
| `src/core/` | The reading of the reflection, and the dump |
| `src/sdk/` | What is foreign: the layout of the engine, the types that every game has and that the layout is checked against, the image of the program, and the calls of the system |
| `src/utils/` | Pieces that know nothing of the project |
| `tests/` | The tests; in `tests/fake/` an engine made for them, and in `tests/host/` a process that has it |
| `build/cmake/`, `build/nix/` | The logic of the build |
| `build/<preset>/` | What a preset builds. Git ignores it |

Dependencies run from the entry through `core` and `sdk` to `utils`, and never back. `target_link_libraries` declares them, and an `#include` that goes another way does not compile. A new directory below `src/` or `tests/` falls under this rule by itself, and a header belongs to the target that is nearest above it. What a system alone can answer is in a file that bears its name, such as `memory_macos.cpp`, so that no source needs an `#ifdef`.
