# The file of a dump

The library writes `dumper-<program>.json` into the temporary directory of the process. It writes beside the file and renames, so the file is either whole or the one before.

## Members

| Member | Holds |
|---|---|
| `image` | The `name` of the program and the `uuid` of its build |
| `objects`, `unreadable` | How many objects the pass that last changed the file read, and how many objects or types it gave up |
| `classes`, `structs` | `path`, `super`, `size`, `alignment`, `properties` |
| `functions` | `path`, `flags`, `native`, `parameters_size`, `parameters` |
| `enums` | `path`, and `constants` with `name` and `value` |

A path is the name of an object behind those of the objects around it, outermost first, with a dot between: `/Script/Engine.Actor.GetOwner`. Flags and addresses are strings in hexadecimal.

## Properties

A property has `name`, `type` (its class, such as `IntProperty`), `offset`, `size` of one element, `count` of elements, and `flags`. By its type it also has:

| Member | Holds |
|---|---|
| `target` | The path of the class, struct, enumeration, or delegate function that the type names |
| `meta` | The class that a property of classes is limited to |
| `bit` | The `byte` and `mask` of a flag in a bit field. A flag with a byte of its own has none |
| `inner` | The properties of an element, of a key and a value, or of the integer under an enumeration |

A property of objects that refers to nothing in the engine has no `target`.

## Functions

`native` is the address in the file of the code that the engine calls, without what the loader added. The `parameters` of a function that a script defines end with its local variables, which lack the flag of a parameter.

## What the file keeps and leaves out

- The file keeps every type that a pass has shown, each as it was read last, because the engine goes on loading types after its startup and lets them go again. The library names on the standard error the types that a later pass reads differently.
- Of the types of one pass that share a path, the first one counts.
- The object that holds the default values of a class of types, such as `Default__Function`, is no type and is left out.
- An object is left out when it is not in the slot that names it, when the collector of the engine has its mark on it, and when the engine replaced it while it was read. All of these count as `unreadable`. When the number is large, the pass met a collection and is worth taking again.
- A pass is not one instant of the engine: the library reads while the engine runs.
- The thread of the library waits for nothing at the end of the process. A program that ends during a pass keeps the file of the pass before.
