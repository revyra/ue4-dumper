#pragma once

#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>

namespace dumper::utils {
  // Writes one JSON document. The caller keeps the nesting balanced and gives
  // each member of an object its key first; the writer places the commas.
  class Json {
  public:
    auto begin_object( ) -> void;
    auto end_object( ) -> void;
    auto begin_array( ) -> void;
    auto end_array( ) -> void;

    auto key( std::string_view name ) -> void;

    // The text is UTF-8.
    auto string( std::string_view text ) -> void;
    auto number( std::int64_t value ) -> void;
    auto number( std::uint64_t value ) -> void;
    auto null( ) -> void;

    auto number( std::signed_integral auto value ) -> void {
      number( std::int64_t { value } );
    }

    auto number( std::unsigned_integral auto value ) -> void {
      number( std::uint64_t { value } );
    }

    // Ends the document and hands it over.
    [[nodiscard]] auto take( ) && -> std::string;

  private:
    auto separate( ) -> void;
    auto quote( std::string_view text ) -> void;

    std::string text_;
    // Whether a value was written at this level, so that the next one needs a
    // comma before it.
    bool follows_ = false;
  };
} // namespace dumper::utils
