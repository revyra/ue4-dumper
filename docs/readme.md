# dumper

A C++23 library that the loader of macOS inserts into a program built on Unreal Engine 4.26. It reads the reflection of the engine out of the running process and writes the classes, structs, functions, and enumerations of the program into one JSON file. The flake brings the toolchain: Clang, LLD, the tools of LLVM, CMake, Ninja, and a sysroot for each platform. The same toolchain builds for Linux and Windows, on a Mac or on Linux, but the sources are written for macOS alone.

## Use

```
DYLD_INSERT_LIBRARIES=build/release/lib/libdumper.dylib <program>
```

A program that is signed with the hardened runtime, or that System Integrity Protection covers, ignores the variable. The library takes no setting. It reports to the standard error of the program and writes `dumper-<program>.json` into the directory that the process has for temporary files:

1. It finds `GUObjectArray`, the pool of names, and `GIsRunning` by their names in the symbol table of the program, so the program must not be stripped.
2. It waits until the engine sets `GIsRunning`, which is when the classes of the program are all there. After five minutes without it, it says so and goes on waiting.
3. It checks the layout in `src/sdk/unreal.hpp` against types that every game of the engine has, one for each member that it writes out of a type: `Class` is its own class, the first classes extend each other and state the sizes that the layout has, `Default__Object` has the flag of a default object, `Vector` is three numbers, `ExecuteUbergraph` is an event with one integer and code in the program, `EAxis` starts with its four constants, the flags of `ARFilter` have a byte each while those of `Actor` share bytes, and `ARFilter` and `Actor` name the types that their properties refer to. A process that lacks one of these or differs in three dumps in a row, before any dump was read, is refused with the reason.
4. It reads every object, keeps those that describe a type, and dumps each class, struct, function, and enumeration.
5. It reads again every ten seconds and writes the file anew when that brought a type that is new or has changed. The engine goes on loading types long after its startup and lets them go again, so the file keeps every type that a dump has shown, each as it was read last. Of the types of one dump that share a path, the first one counts.

The library reads while the engine runs and never calls into it. Each read is a copy that the system makes, so a pointer that leads nowhere costs one object and no crash. An object is also left out when it is not in the slot that names it, when the collector of the engine has its mark on it, and when the engine replaced it while it was read. The file counts all of these as `unreadable`; when the number is large, the dump met a collection and is worth taking again. The dump is therefore not one instant of the engine. Its thread waits for nothing at the end of the process: a program that ends during a dump keeps the file of the dump before.

The layout in `src/sdk/unreal.hpp` is that of one build, read from its code; the header names the build and, beside each member, the function that shows it. Another build needs its own reading, and the library says so when the UUID of the program is another.

## Output

| Member | Holds |
|---|---|
| `image` | The `name` of the program and the `uuid` of its build |
| `objects`, `unreadable` | How many objects the dump that last changed the file read, and how many objects or types it gave up |
| `classes`, `structs` | `path`, `super`, `size`, `alignment`, `properties` |
| `functions` | `path`, `flags`, `native`, `parameters_size`, `parameters` |
| `enums` | `path`, and `constants` with `name` and `value` |

A path is the name of an object behind those of the objects around it, outermost first, with a dot between: `/Script/Engine.Actor.GetOwner`. A property has `name`, `type` (its class, such as `IntProperty`), `offset`, `size` of one element, `count` of elements, and `flags`. By its type it also has `target`, the path of the class, struct, enumeration, or delegate function that the type names; `meta`, the class that a property of classes is limited to; `bit`, the `byte` and `mask` of a flag in a bit field, which a flag with a byte of its own does not have; and `inner`, the properties of an element, of a key and a value, or of the integer under an enumeration. Flags and addresses are strings in hexadecimal. `native` is the address in the file of the code that the engine calls, without what the loader added. The `parameters` of a function that a script defines end with its local variables, which lack the flag of a parameter. The object that holds the default values of a class of types, such as `Default__Function`, is no type and is left out.

## Layout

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

## Build

```
nix develop
cmake --workflow --preset debug
```

The workflow configures, builds, and tests. `release`, `asan`, and `tsan` have one too. The preset `lint` runs clang-tidy with each build, by the checks of `.clang-tidy`, which clangd shows in an editor as well. `nix flake check` builds and tests `release`, `asan`, `tsan`, and `lint`. An Intel Mac is another platform and needs the shell `cross`:

```
nix develop .#cross
cmake --preset macos-x64
cmake --build --preset macos-x64
```

That platform has no sanitizers and no `__builtin_available`, and the layout was read from a build for arm64 only. The presets `linux-arm64`, `linux-x64`, `windows-arm64`, and `windows-x64` configure the toolchain of their system and end with an error, because no source is written for it.

The tests need no program of the engine. The unit tests read an engine that `tests/fake/` lays out in their own memory by the offsets of `src/sdk/unreal.hpp`, and the tests `load` and `unread` insert the library into `tests/host/`, which has that engine under the symbols of a real one. They tell whether the library follows the layout, and not whether the layout is that of a real program: only a run in one tells that.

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
