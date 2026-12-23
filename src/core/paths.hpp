#pragma once

#include "core/names.hpp"
#include "core/objects.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>

namespace dumper {
  // No chain of the engine is this deep: of the objects around an object, or
  // of the classes under a class. One that goes on was torn while it was read.
  inline constexpr std::size_t deepest = 64;

  // The paths of the objects of one dump. A path is kept once it is known,
  // because the objects around a type are asked for with every type in them.
  class Paths {
  public:
    explicit Paths( sdk::Address names ) : names_ { names } { }

    // The text of a name. There is none when the pool cannot give it.
    [[nodiscard]] auto text( sdk::unreal::Name name )
      -> std::optional< std::string > {
      return names_.text( name );
    }

    // Takes the head of an object as the array had it. From then on the
    // object is named by that head, and not by what is at its address later.
    auto keep( Object const &object ) -> void {
      headers_.emplace( object.address, object );
    }

    // The path of an object. Empty for no object. There is none for an object
    // whose names cannot be read, so that the two are not taken for each other.
    [[nodiscard]] auto of( sdk::Address address )
      -> std::optional< std::string >;

    // Lets the paths go, and not the heads. What was named before a head was
    // kept is named anew.
    auto forget( ) -> void {
      paths_.clear( );
    }

  private:
    // The head that was kept, or else the one that is there now.
    [[nodiscard]] auto header( sdk::Address address ) const
      -> std::optional< Object >;

    Names                                           names_;
    std::unordered_map< sdk::Address, Object >      headers_;
    std::unordered_map< sdk::Address, std::string > paths_;
  };
} // namespace dumper
