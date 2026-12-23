#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

// What the reflection of the engine says about its types, read out of the
// process that the engine runs in. An object is named by its path: its own name
// behind those of the objects around it, outermost first, with a dot between.
namespace dumper {
  // Where the engine keeps its state in this process.
  struct Engine {
    // The array of all objects, and the pool of all names.
    std::uintptr_t objects = 0;
    std::uintptr_t names   = 0;

    // What the loader added to each address of the file. An address of code is
    // dumped without it, so that it is the one a disassembler shows.
    std::uintptr_t slide = 0;

    // The code of the program: where it starts in the addresses of its file,
    // and how long it is. The code of a function that every game has must lie
    // in it.
    std::uintptr_t code      = 0;
    std::size_t    code_size = 0;
  };

  // Where a flag of a bit field is: the byte, counted from the offset of the
  // property, and the bit in it.
  struct Bit {
    std::uint8_t byte = 0;
    std::uint8_t mask = 0;

    friend auto operator== ( Bit const &, Bit const & ) -> bool = default;
  };

  struct Property {
    std::string name;

    // The class of the property, such as IntProperty.
    std::string type;

    // Where an object keeps the property, how large one element is, and how
    // many elements there are.
    std::int32_t offset = 0;
    std::int32_t size   = 0;
    std::int32_t count  = 0;

    std::uint64_t flags = 0;

    // The path of what the type names: a class, a struct, an enumeration, or
    // the function that a delegate calls. Empty when it names nothing.
    std::string target;

    // The path of the class that a property of classes is limited to.
    std::string meta;

    // Of a flag that shares its byte with others. A flag without it has its
    // bytes to itself, as a bool does.
    std::optional< Bit > bit;

    // The element of a container, the key and the value of a map, or the
    // integer under an enumeration.
    std::vector< Property > inner;

    friend auto operator== ( Property const &, Property const & ) -> bool
      = default;
  };

  // A class or a struct.
  struct Struct {
    std::string path;

    // The path of the struct that this one extends. Empty when it extends none.
    std::string super;

    std::int32_t size      = 0;
    std::int32_t alignment = 0;

    std::vector< Property > properties;

    friend auto operator== ( Struct const &, Struct const & ) -> bool = default;
  };

  struct Function {
    std::string   path;
    std::uint32_t flags = 0;

    // The address in the file of the code that the engine calls. Zero when the
    // function has none.
    std::uintptr_t native = 0;

    // The size of the block that holds the parameters and the result.
    std::uint16_t parameters_size = 0;

    // The parameters and the result, each with the flag of one. A function
    // that a script defines has its local variables behind them, without it.
    std::vector< Property > parameters;

    friend auto operator== ( Function const &, Function const & ) -> bool
      = default;
  };

  struct Constant {
    std::string  name;
    std::int64_t value = 0;

    friend auto operator== ( Constant const &, Constant const & ) -> bool
      = default;
  };

  struct Enum {
    std::string             path;
    std::vector< Constant > constants;

    friend auto operator== ( Enum const &, Enum const & ) -> bool = default;
  };

  struct Dump {
    std::vector< Struct >   classes;
    std::vector< Struct >   structs;
    std::vector< Function > functions;
    std::vector< Enum >     enums;

    // How many objects were read, and how many were given up: those that the
    // array names and that are not there or not in their slot, those that the
    // collector had its mark on, those whose class cannot be told,
    // and the types that could not be read to their end or that changed while
    // they were read. The engine runs while it is read.
    std::size_t objects    = 0;
    std::size_t unreadable = 0;
  };

  enum class DumpError : std::uint8_t {
    // The engine did not show its objects. It may do so later.
    objects_unreadable,

    // The engine showed objects that the layout does not describe.
    class_of_classes_missing,
    core_class_missing,
    inheritance_differs,
    sizes_differ,
    defaults_differ,
  };

  // What the engine says about a type that every game has and no game says:
  // of the properties of a struct, of a function, of the constants of an
  // enumeration, of the bits of a flag, or of what a property refers to.
  enum class Difference : std::uint8_t {
    properties,
    function,
    constants,
    bits,
    targets,
  };

  // A type of every game that the engine reads otherwise, by its path. The
  // path is one of the tables of known types, which are there for as long as
  // the library is.
  struct TypeMismatch {
    std::string_view path;
    Difference       difference = Difference::properties;

    friend auto operator== ( TypeMismatch const &, TypeMismatch const & )
      -> bool = default;
  };

  // Why a dump was refused: over the engine as a whole, or over one type.
  struct Refusal {
    std::variant< DumpError, TypeMismatch > reason;

    friend auto operator== ( Refusal const &, Refusal const & ) -> bool
      = default;

    friend auto operator== ( Refusal const &refusal, DumpError error ) -> bool {
      return refusal.reason
          == std::variant< DumpError, TypeMismatch > { error };
    }

    // Whether it was refused over a type that differs so, whichever type.
    friend auto operator== ( Refusal const &refusal, Difference difference )
      -> bool {
      auto const *const mismatch
        = std::get_if< TypeMismatch >( &refusal.reason );

      return mismatch != nullptr && mismatch->difference == difference;
    }
  };

  // Reads the types of the engine. Before that it compares what it knows of
  // the layout of the engine with types that every game has, one for each
  // member that it writes out of a type, and refuses a process that differs:
  // its dump would be made of noise.
  [[nodiscard]] auto dump( Engine const &engine )
    -> std::expected< Dump, Refusal >;

  // Says in a sentence what the layout of the engine differed in.
  [[nodiscard]] auto describe( Refusal const &refusal ) -> std::string;

  // What a dump changed in an archive.
  struct Change {
    // How many types the archive did not have.
    std::size_t added = 0;

    // The paths of the types that the dump reads differently than the archive
    // had them.
    std::vector< std::string > replaced;

    // How many types of the dump had the path of a type before them in the
    // same dump. An engine has two objects of one path while it replaces a
    // type that a script defines.
    std::size_t repeated = 0;
  };

  // Whether the dump left the types of the archive as they were.
  [[nodiscard]] inline auto is_empty( Change const &change ) -> bool {
    return change.added == 0 && change.replaced.empty( );
  }

  // Every type that the dumps of one program have shown. The engine loads
  // types as it needs them and lets them go again, so a dump has only those of
  // its moment, and the archive keeps what the dumps had between them.
  class Archive {
  public:
    // Takes the types of a dump in: a type that the archive has is replaced by
    // what the dump says about it now, and one that the dump lacks stays. Of
    // the types of a dump that share a path the first one counts, so that two
    // of them do not replace each other with every dump.
    auto add( Dump fresh ) -> Change;

    // The types in the order in which they first came. The numbers of objects
    // are those of the last dump that changed a type, so that they belong to
    // what was written when the types last changed.
    [[nodiscard]] auto types( ) const -> Dump const & {
      return all_;
    }

  private:
    // Where in its list the type of a path is, and the number of the dump
    // that had the path last.
    struct Place {
      std::size_t position = 0;
      std::size_t dump     = 0;
    };

    using Index = std::unordered_map< std::string, Place >;

    template < typename Type >
    auto merge( std::vector< Type > &into, Index &index,
                std::vector< Type > fresh, Change &change ) const -> void;

    Dump        all_;
    std::size_t dumps_ = 0;
    Index       classes_;
    Index       structs_;
    Index       functions_;
    Index       enums_;
  };

  // The program that a dump was taken from.
  struct Source {
    std::string_view name;

    // The identifier of its build, when it has one.
    std::optional< std::string_view > uuid;
  };

  // The dump as one JSON document. docs/readme.md describes it.
  [[nodiscard]] auto to_json( Dump const &dump, Source const &source )
    -> std::string;
} // namespace dumper
