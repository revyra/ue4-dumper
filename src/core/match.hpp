#pragma once

#include "core/dump.hpp"
#include "sdk/known.hpp"

#include <optional>

// Holds what a dump read of a type against what every game has it as.
namespace dumper {
  // What the engine says about a struct otherwise than `expected`, by the
  // member of the layout that this speaks against: the properties of a struct,
  // what a property refers to, or the bits of a flag. None when it says
  // nothing otherwise.
  [[nodiscard]] auto mismatch( Struct const                     &read,
                               sdk::unreal::known::Struct const &expected )
    -> std::optional< Difference >;

  [[nodiscard]] auto matches( Function const                     &read,
                              sdk::unreal::known::Function const &expected )
    -> bool;

  [[nodiscard]] auto matches( Enum const                            &read,
                              sdk::unreal::known::Enumeration const &expected )
    -> bool;
} // namespace dumper
