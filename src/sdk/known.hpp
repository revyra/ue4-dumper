#pragma once

#include "sdk/unreal.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// The types that every game of Unreal Engine 4.26 has, and what the engine
// says about each, by the engine as it is published. They are what a layout is
// held against: a layout that reads one of them otherwise, or not at all, is
// not the layout of the engine that is read. Each type is here for the members
// of the layout that reading it proves, and a type of another engine goes into
// these tables and needs no code.
namespace dumper::sdk::unreal::known {
  // The first classes, which the others are told by, and the object that holds
  // the default values of the first of them.
  namespace first {
    inline constexpr std::string_view object    = "/Script/CoreUObject.Object";
    inline constexpr std::string_view field     = "/Script/CoreUObject.Field";
    inline constexpr std::string_view structure = "/Script/CoreUObject.Struct";
    inline constexpr std::string_view type      = "/Script/CoreUObject.Class";
    inline constexpr std::string_view script_struct
      = "/Script/CoreUObject.ScriptStruct";
    inline constexpr std::string_view function = "/Script/CoreUObject.Function";
    inline constexpr std::string_view enumeration = "/Script/CoreUObject.Enum";
    inline constexpr std::string_view default_object
      = "/Script/CoreUObject.Default__Object";
  } // namespace first

  // A property of a known type. What is empty or zero is not asked for.
  struct Member {
    std::string_view name;

    // The class of the property, such as IntProperty.
    std::string_view type;

    // Where an object keeps it. A program may move the members of a class, so
    // only a struct that no program changes is asked.
    std::optional< std::int32_t > offset;

    // The size of one element, and with it that there is one element.
    std::int32_t size = 0;

    // The flags that it has at least.
    std::uint64_t flags = 0;

    // The path of what its type names.
    std::string_view target;

    // The class of the one property that it holds, and the size of that.
    std::string_view inner;
    std::int32_t     inner_size = 0;
  };

  // How a type keeps its flags.
  enum class Flags : std::uint8_t {
    unasked,

    // It has flags, and each has a byte of its own.
    whole,

    // It has flags in bit fields of one byte, each with one bit that no other
    // flag of that byte has.
    shared,
  };

  // A class or a struct.
  struct Struct {
    std::string_view path;
    std::int32_t     size      = 0;
    std::int32_t     alignment = 0;

    // Whether it has these members and no other, in this order. A program
    // adds members to a class, so only a struct that no program changes is
    // asked.
    bool                      exact = false;
    std::span< Member const > members;
    Flags                     flags = Flags::unasked;
  };

  struct Function {
    std::string_view path;

    // The flags that it has, and those that it lacks.
    std::uint32_t set   = 0;
    std::uint32_t clear = 0;

    std::uint16_t parameters_size = 0;

    // These parameters and no other, in this order.
    std::span< Member const > parameters;
  };

  struct Constant {
    std::string_view name;
    std::int64_t     value = 0;
  };

  struct Enumeration {
    std::string_view path;

    // What it starts with. The engine adds a constant of its own behind those
    // of the program.
    std::span< Constant const > first;
  };

  namespace members {
    // What the engine gives every number by itself.
    inline constexpr auto number = property::flag::number;

    inline constexpr std::array vector {
      Member {
              .name       = "X",
              .type       = "FloatProperty",
              .offset     = 0,
              .size       = 4,
              .flags      = number,
              .target     = {},
              .inner      = {},
              .inner_size = 0,
              },
      Member {
              .name       = "Y",
              .type       = "FloatProperty",
              .offset     = 4,
              .size       = 4,
              .flags      = number,
              .target     = {},
              .inner      = {},
              .inner_size = 0,
              },
      Member {
              .name       = "Z",
              .type       = "FloatProperty",
              .offset     = 8,
              .size       = 4,
              .flags      = number,
              .target     = {},
              .inner      = {},
              .inner_size = 0,
              },
    };

    inline constexpr std::array filter {
      Member {
              .name       = "PackageNames",
              .type       = "ArrayProperty",
              .offset     = std::nullopt,
              .size       = 0,
              .flags      = 0,
              .target     = {},
              .inner      = "NameProperty",
              .inner_size = std::int32_t { sizeof( Name ) },
              },
    };

    inline constexpr std::array actor {
      Member {
              .name       = "Owner",
              .type       = "ObjectProperty",
              .offset     = std::nullopt,
              .size       = 0,
              .flags      = 0,
              .target     = "/Script/Engine.Actor",
              .inner      = {},
              .inner_size = 0,
              },
      Member {
              .name       = "SpawnCollisionHandlingMethod",
              .type       = "EnumProperty",
              .offset     = std::nullopt,
              .size       = 0,
              .flags      = 0,
              .target     = "/Script/Engine.ESpawnActorCollisionHandlingMethod",
              .inner      = "ByteProperty",
              .inner_size = 1,
              },
    };

    inline constexpr std::array event {
      Member {
              .name       = "EntryPoint",
              .type       = "IntProperty",
              .offset     = 0,
              .size       = 4,
              .flags      = number | property::flag::parameter,
              .target     = {},
              .inner      = {},
              .inner_size = 0,
              },
    };

  } // namespace members

  namespace constants {
    inline constexpr std::array axis {
      Constant { .name = "EAxis::None", .value = 0 },
      Constant {    .name = "EAxis::X", .value = 1 },
      Constant {    .name = "EAxis::Y", .value = 2 },
      Constant {    .name = "EAxis::Z", .value = 3 },
    };
  } // namespace constants

  // Vector tells where a struct keeps its size and its alignment, and a
  // property its name, class, offset, size, count, and flags. ARFilter tells
  // where a container keeps its element, and where a flag keeps the bits of
  // its byte that are flags.
  inline constexpr std::array structs {
    Struct {
            .path      = "/Script/CoreUObject.Vector",
            .size      = 12,
            .alignment = 4,
            .exact     = true,
            .members   = members::vector,
            .flags     = Flags::unasked,
            },
    Struct {
            .path      = "/Script/CoreUObject.ARFilter",
            .size      = 0,
            .alignment = 0,
            .exact     = false,
            .members   = members::filter,
            .flags     = Flags::whole,
            },
  };

  // Actor tells where a property keeps what its type refers to, the first
  // thing and the second, and where a flag keeps its byte and its bit.
  inline constexpr std::array classes {
    Struct {
            .path      = "/Script/Engine.Actor",
            .size      = 0,
            .alignment = 0,
            .exact     = false,
            .members   = members::actor,
            .flags     = Flags::shared,
            },
  };

  // ExecuteUbergraph is an event that a script defines, so the code that the
  // engine calls for it is in the program. It tells where a function keeps
  // its flags, the size of its parameters, and its code.
  inline constexpr std::array functions {
    Function {
              .path            = "/Script/CoreUObject.Object.ExecuteUbergraph",
              .set             = function::flag::event | function::flag::script_event,
              .clear           = function::flag::native,
              .parameters_size = 4,
              .parameters      = members::event,
              },
  };

  // EAxis tells where an enumeration keeps its constants, and a constant its
  // value.
  inline constexpr std::array enumerations {
    Enumeration {
                 .path  = "/Script/CoreUObject.EAxis",
                 .first = constants::axis,
                 },
  };
} // namespace dumper::sdk::unreal::known
