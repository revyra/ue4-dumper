#pragma once

#include "core/dump.hpp"
#include "core/objects.hpp"
#include "core/paths.hpp"
#include "sdk/memory.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace dumper {
  // Reads what the objects that describe a type say. Each answer is of an
  // object as the array had it: there is none when the object cannot be read
  // to its end, when it refers to an object that cannot be named, and when the
  // engine put another object in its place meanwhile.
  class Types {
  public:
    explicit Types( Engine const &engine ) :
      paths_ { engine.names },
      slide_ { engine.slide } { }

    [[nodiscard]] auto paths( ) -> Paths & {
      return paths_;
    }

    // A class or a struct.
    [[nodiscard]] auto structure( Object const &object )
      -> std::optional< Struct >;

    [[nodiscard]] auto function( Object const &object )
      -> std::optional< Function >;

    [[nodiscard]] auto enumeration( Object const &object )
      -> std::optional< Enum >;

  private:
    // A property, and the one that follows it in its struct.
    struct Link {
      Property     property;
      sdk::Address next = 0;
    };

    // The properties of a struct, from the first one on.
    auto properties( sdk::Address first )
      -> std::optional< std::vector< Property > >;

    auto property( sdk::Address address, std::size_t depth )
      -> std::optional< Link >;

    // What the class of a property keeps behind the shared members.
    struct Tail {
      std::string             target;
      std::string             meta;
      std::optional< Bit >    bit;
      std::vector< Property > inner;
    };

    // There is none when the tail cannot be read, and when it refers to an
    // object that cannot be named: an empty name stands for no object alone.
    auto tail( std::string_view type, sdk::Address place, std::size_t depth )
      -> std::optional< Tail >;

    // The properties at the places, one level further in. There is none when
    // one of them cannot be read, or the level is one too many.
    auto nest( std::span< sdk::Address const > places, std::size_t depth )
      -> std::optional< std::vector< Property > >;

    // The name of a class of properties, such as IntProperty.
    auto property_class( sdk::Address address ) -> std::optional< std::string >;

    Paths          paths_;
    std::uintptr_t slide_;

    std::unordered_map< sdk::Address, std::string > property_classes_;
  };
} // namespace dumper
