#include "utils/json.hpp"

#include <cstdint>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace dumper::utils {
  auto Json::begin_object( ) -> void {
    separate( );
    text_.push_back( '{' );

    follows_ = false;
  }

  auto Json::end_object( ) -> void {
    text_.push_back( '}' );

    follows_ = true;
  }

  auto Json::begin_array( ) -> void {
    separate( );
    text_.push_back( '[' );

    follows_ = false;
  }

  auto Json::end_array( ) -> void {
    text_.push_back( ']' );

    follows_ = true;
  }

  auto Json::key( std::string_view name ) -> void {
    separate( );
    quote( name );
    text_.push_back( ':' );

    // The value of the key belongs to it, and no comma parts them.
    follows_ = false;
  }

  auto Json::string( std::string_view text ) -> void {
    separate( );
    quote( text );

    follows_ = true;
  }

  auto Json::number( std::int64_t value ) -> void {
    separate( );
    std::format_to( std::back_inserter( text_ ), "{}", value );

    follows_ = true;
  }

  auto Json::number( std::uint64_t value ) -> void {
    separate( );
    std::format_to( std::back_inserter( text_ ), "{}", value );

    follows_ = true;
  }

  auto Json::null( ) -> void {
    separate( );
    text_.append( "null" );

    follows_ = true;
  }

  auto Json::take( ) && -> std::string {
    text_.push_back( '\n' );

    return std::move( text_ );
  }

  auto Json::separate( ) -> void {
    if ( follows_ ) {
      text_.push_back( ',' );
    }
  }

  auto Json::quote( std::string_view text ) -> void {
    text_.push_back( '"' );

    for ( char const symbol : text ) {
      if ( symbol == '"' || symbol == '\\' ) {
        text_.push_back( '\\' );
        text_.push_back( symbol );
      } else if ( static_cast< unsigned char >( symbol ) < 0x20 ) {
        std::format_to( std::back_inserter( text_ ), R"(\u{:04x})",
                        static_cast< unsigned >( symbol ) );
      } else {
        text_.push_back( symbol );
      }
    }

    text_.push_back( '"' );
  }
} // namespace dumper::utils
