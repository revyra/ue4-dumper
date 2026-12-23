# dumper

[![check](https://github.com/revyra/ue4-dumper/actions/workflows/check.yml/badge.svg)](https://github.com/revyra/ue4-dumper/actions/workflows/check.yml)

A reflection dumper for Unreal Engine 4.26. It is a C++23 library that the loader of macOS inserts into a running game. From inside the process it reads the reflection of the engine and writes every class, struct, function, and enumeration to one JSON file.

Tested on Wuthering Waves 4.0, macOS arm64. Four minutes into a session the file holds 5,761 classes, 4,250 structs, 23,536 functions, and 2,100 enumerations, taken from 293,709 objects, and one pass over the engine takes 0.3 to 3 seconds. The project is a study of how the engine lays out its reflection in a shipped program; see the [disclaimer](#disclaimer).

## Output

One file, `dumper-<program>.json`. Abridged here; [output.md](output.md) describes every member.

```jsonc
{
  "image": { "name": "Client-Mac-Shipping", "uuid": "DA19F956-AD85-321F-A82C-B97D9611E79E" },
  "objects": 293709, "unreadable": 0,
  "classes": [
    { "path": "/Script/Engine.Actor", "super": "/Script/CoreUObject.Object", "size": 688, "alignment": 8,
      "properties": [
        { "name": "bHidden", "type": "BoolProperty", "offset": 96, "size": 1, "count": 1,
          "flags": "0x48001200000035", "bit": { "byte": 0, "mask": 32 } },
        { "name": "Owner", "type": "ObjectProperty", "offset": 288, "size": 8, "count": 1,
          "flags": "0x28081140000220", "target": "/Script/Engine.Actor" }
        // and 89 more
      ] }
  ],
  "structs": [ /* the shape of a class */ ],
  "functions": [
    { "path": "/Script/Engine.Actor.GetOwner", "flags": "0x54020401", "native": "0x107a82670",
      "parameters_size": 8, "parameters": [ /* properties, the return value among them */ ] }
  ],
  "enums": [
    { "path": "/Script/CoreUObject.EAxis", "constants": [ { "name": "EAxis::X", "value": 1 } ] }
  ]
}
```

## Build

```
nix develop
cmake --workflow --preset release
```

The flake brings the whole toolchain: Clang, LLD, CMake, Ninja, and a sysroot for each platform. The workflow configures, builds, and tests. The tests need no game: they run against an engine that `tests/fake/` lays out in memory by the same offsets. [build.md](build.md) covers the presets, the options, the tests, and the layout of the sources.

## Run

```
DYLD_INSERT_LIBRARIES=$PWD/build/release/lib/libdumper.dylib <program>
open -b <bundle id> --env DYLD_INSERT_LIBRARIES=$PWD/build/release/lib/libdumper.dylib --stderr dumper.log
```

The second form starts an app by its bundle. The library takes no setting. It reports each pass to the standard error of the program and writes the file into the temporary directory of the process, which for a sandboxed app is `~/Library/Containers/<bundle id>/Data/tmp/`. A program that is signed with the hardened runtime ignores the variable unless its entitlements allow it, and so does one that System Integrity Protection covers.

## How it works

1. It finds `GUObjectArray`, the pool of names, and `GIsRunning` in the symbol table of the program, and waits until the engine says that its startup is over.
2. It checks its layout of the engine against types that every game of the engine has, such as `Object`, `Class`, `Vector`, `Actor`, and `EAxis`: one check for each member that it later writes. A process that does not match is refused with the reason, and no wrong dump is written.
3. It reads every object, keeps those that describe a type, and follows each property to the type that it refers to.
4. It reads again every ten seconds and writes the file anew when a pass brought a type that is new or has changed. The engine loads types long after its startup and lets them go again, so the file keeps every type that the session has shown.

The library never calls into the engine and never follows a pointer of the engine by itself. Each read is a copy that the kernel makes with `mach_vm_read_overwrite`, so a pointer that leads nowhere costs one object and no crash. What the engine removes or replaces under the reader is counted as `unreadable`.

## Another game, another platform

The reader follows the reflection of the engine and knows nothing of the game. Two things tie it to the build that it was tested on:

- **The layout.** [`src/sdk/unreal.hpp`](../src/sdk/unreal.hpp) holds the offsets, read from the code of that build, and names beside each member the engine function that shows it. That build keeps the case of a name, which makes `FName` twelve bytes and moves every member behind one, so a game on the engine as it is published needs its offsets read again. The check of the layout says when they are wrong.
- **The symbols.** The three globals are found by their names, so the program must not be stripped.

What a system alone can answer is in three sources of `src/sdk/`: `image_macos.cpp` finds the program and its symbols, `memory_macos.cpp` copies memory, and `console_macos.cpp` reports. The build already has a toolchain, a sysroot, and presets for Linux and Windows on arm64 and x64. Those presets end at configuration until the three sources exist for their system. No port has been written or tested.

## Disclaimer

The project exists to study the reflection of Unreal Engine. Inside the process it only reads memory: it changes nothing there and calls nothing, and it holds no code and no asset of any game. It is not affiliated with Epic Games or Kuro Games, and neither endorses it; Unreal Engine and Wuthering Waves are trademarks of their owners. The terms of a program may forbid loading code into it, so use the library only with software that you are allowed to analyze.

## License

The project is free software under the GNU Affero General Public License, version 3 or, at your option, any later version (`AGPL-3.0-or-later`). The text is in [`license`](../license). It comes without any warranty.
