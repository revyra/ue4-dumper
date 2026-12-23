#include "utils/utf.hpp"

#include <string>
#include <string_view>

namespace dumper::utils {
  namespace {
    constexpr char32_t replacement = 0xFFFD;

    // The first code unit that is the first half of a surrogate pair.
    constexpr char32_t first_high_surrogate = 0xD800;

    // The first code unit that is the second half of a surrogate pair.
    constexpr char32_t first_low_surrogate = 0xDC00;

    // The first code point that UTF-16 writes as a surrogate pair.
    constexpr char32_t first_supplementary = 0x1'0000;

    constexpr auto is_high_surrogate( char32_t unit ) -> bool {
      return unit >= first_high_surrogate && unit <= 0xDBFF;
    }

    constexpr auto is_low_surrogate( char32_t unit ) -> bool {
      return unit >= first_low_surrogate && unit <= 0xDFFF;
    }

    // The low bits of a code point, as a byte that continues a sequence.
    constexpr auto continuation( char32_t point, unsigned shift ) -> char {
      return static_cast< char >( 0x80U | ( ( point >> shift ) & 0x3FU ) );
    }

    auto append( std::string &text, char32_t point ) -> void {
      if ( point < 0x80 ) {
        text.push_back( static_cast< char >( point ) );
      } else if ( point < 0x800 ) {
        text.push_back( static_cast< char >( 0xC0U | ( point >> 6U ) ) );
        text.push_back( continuation( point, 0 ) );
      } else if ( point < first_supplementary ) {
        text.push_back( static_cast< char >( 0xE0U | ( point >> 12U ) ) );
        text.push_back( continuation( point, 6 ) );
        text.push_back( continuation( point, 0 ) );
      } else {
        text.push_back( static_cast< char >( 0xF0U | ( point >> 18U ) ) );
        text.push_back( continuation( point, 12 ) );
        text.push_back( continuation( point, 6 ) );
        text.push_back( continuation( point, 0 ) );
      }
    }
  } // namespace

  auto to_utf8( std::u16string_view text ) -> std::string {
    std::string result;

    result.reserve( text.size( ) );

    while ( !text.empty( ) ) {
      char32_t const unit = text.front( );

      text.remove_prefix( 1 );

      if ( !is_high_surrogate( unit ) ) {
        append( result, is_low_surrogate( unit ) ? replacement : unit );

        continue;
      }

      char32_t const next = text.empty( ) ? 0 : text.front( );

      if ( !is_low_surrogate( next ) ) {
        append( result, replacement );

        continue;
      }

      append( result, first_supplementary
                        + ( ( unit - first_high_surrogate ) << 10U )
                        + ( next - first_low_surrogate ) );
      text.remove_prefix( 1 );
    }

    return result;
  }
} // namespace dumper::utils
