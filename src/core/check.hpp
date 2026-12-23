#pragma once

#include "core/dump.hpp"
#include "core/objects.hpp"
#include "core/types.hpp"

#include <expected>
#include <optional>
#include <span>

namespace dumper {
  // What a dump has found before it reads a type.
  struct Found {
    // The objects that describe a type.
    std::span< Object const > types;

    // The object that holds the default values of Object, found among the
    // objects that have the flag of a default object.
    std::optional< Object > default_object;
  };

  // Compares the layout that the project knows with what the engine says about
  // types that every game has. Each member that a dump writes out of a type is
  // behind one of the answers, so a layout that differs in one is refused and
  // does not fill a dump with noise.
  [[nodiscard]] auto check( Found const &found, Types &types,
                            Engine const &engine )
    -> std::expected< void, DumpError >;
} // namespace dumper
