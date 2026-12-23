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
    // when the pool has no such name, or cannot be read where the name is.
    [[nodiscard]] auto text( sdk::unreal::Name name )
      -> std::optional< std::string >;

  private:
    [[nodiscard]] auto decode( std::uint32_t identifier )
      -> std::optional< std::string >;

    // Whether the pool has allocated the block. An id is a number that may be
    // noise, and behind the last block the table holds no blocks.
    [[nodiscard]] auto has_block( std::uint32_t block ) -> bool;

    sdk::Address                                     pool_;
    std::unordered_map< std::uint32_t, std::string > texts_;

    // The last block that the pool was seen to have.
    std::uint32_t last_block_ = 0;
  };
} // namespace dumper
