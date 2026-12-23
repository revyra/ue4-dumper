#pragma once

#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

namespace dumper {
  // The pool of names of the engine. A text is read once and kept, because most
  // names are asked for again and again.
  class Names {
  public:
    explicit Names( sdk::Address pool ) : pool_ { pool } { }

    // The text of a name as UTF-8, with its number behind it. There is none
    // when the pool cannot be read where the name points to.
    [[nodiscard]] auto text( sdk::unreal::Name name )
      -> std::optional< std::string >;

  private:
    [[nodiscard]] auto decode( std::uint32_t identifier ) const
      -> std::optional< std::string >;

    sdk::Address                                     pool_;
    std::unordered_map< std::uint32_t, std::string > texts_;
  };
} // namespace dumper
