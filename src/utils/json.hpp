#pragma once

#include <concepts>
#include <format>
#include <iterator>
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
    auto null( ) -> void;

    // An integer of any width, written as a number. A truth value is no
    // number and does not compile, so that none is written as 0 or 1 by
    // accident.
    template < std::integral Value >
      requires ( !std::same_as< Value, bool > )
    auto number( Value value ) -> void {
      separate( );
      std::format_to( std::back_inserter( text_ ), "{:d}", value );

      follows_ = true;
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
