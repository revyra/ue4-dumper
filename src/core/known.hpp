#pragma once

#include "core/dump.hpp"

#include <string_view>

// The types that every game of the engine has, and what the engine says about
// each. A layout that reads one of them otherwise, or not at all, is not the
// layout of the engine that is read.
namespace dumper::known {
  namespace path {
    inline constexpr std::string_view object    = "/Script/CoreUObject.Object";
    inline constexpr std::string_view field     = "/Script/CoreUObject.Field";
    inline constexpr std::string_view structure = "/Script/CoreUObject.Struct";
    inline constexpr std::string_view type      = "/Script/CoreUObject.Class";
    inline constexpr std::string_view script_struct
      = "/Script/CoreUObject.ScriptStruct";
    inline constexpr std::string_view function = "/Script/CoreUObject.Function";
    inline constexpr std::string_view enumeration = "/Script/CoreUObject.Enum";

    // The object that holds the default values of Object.
    inline constexpr std::string_view default_object
      = "/Script/CoreUObject.Default__Object";

    inline constexpr std::string_view vector = "/Script/CoreUObject.Vector";
    inline constexpr std::string_view axis   = "/Script/CoreUObject.EAxis";
    inline constexpr std::string_view filter = "/Script/CoreUObject.ARFilter";
    inline constexpr std::string_view actor  = "/Script/Engine.Actor";

    // The enumeration of the ways in which an actor is spawned.
    inline constexpr std::string_view method
      = "/Script/Engine.ESpawnActorCollisionHandlingMethod";
    inline constexpr std::string_view event
      = "/Script/CoreUObject.Object.ExecuteUbergraph";
  } // namespace path

  // Three numbers of four bytes, one behind the other. This tells where a
  // struct keeps its size and its alignment, and a property its name, class,
  // offset, size, count, and flags.
  [[nodiscard]] auto is_vector( Struct const &read ) -> bool;

  // An event that a script defines, with one integer for a parameter. This
  // tells where a function keeps its flags and the size of its parameters.
  [[nodiscard]] auto is_event( Function const &read ) -> bool;

  // The constants None, X, Y, and Z, numbered from zero. This tells where an
  // enumeration keeps its constants, and a constant its value.
  [[nodiscard]] auto is_axis( Enum const &read ) -> bool;

  // Flags that have a byte each: the struct has no bit field. This tells where
  // a flag keeps the bits of its byte that are flags.
  [[nodiscard]] auto has_whole_flags( Struct const &read ) -> bool;

  // Flags that share bytes, each in the byte at its offset with one bit that
  // no other flag of that byte has. This tells where a flag keeps its byte and
  // its bit.
  [[nodiscard]] auto has_bit_fields( Struct const &read ) -> bool;

  // A list of names under PackageNames. This tells where a container keeps its
  // element.
  [[nodiscard]] auto lists_names( Struct const &read ) -> bool;

  // An actor under Owner, and under SpawnCollisionHandlingMethod an
  // enumeration over a byte. This tells where a property keeps what its type
  // refers to, the first thing and the second.
  [[nodiscard]] auto names_targets( Struct const &read ) -> bool;
} // namespace dumper::known
