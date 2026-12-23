#include "utils/bytes.hpp"
#include "utils/json.hpp"
#include "utils/utf.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <doctest/doctest.h>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace {
  namespace utils = dumper::utils;

  constexpr std::array bytes {
    std::byte { 0x01 }, std::byte { 0x02 }, std::byte { 0x03 },
    std::byte { 0x04 }, std::byte { 0x05 },
  };
} // namespace

TEST_CASE( "an object is loaded only where the bytes hold all of it" ) {
  std::span< std::byte const > const view { bytes };

  CHECK( utils::load< std::uint32_t >( view, 0 ) == 0x0403'0201 );
  CHECK( utils::load< std::uint32_t >( view, 1 ) == 0x0504'0302 );
  CHECK( utils::load< std::uint32_t >( view, 2 ) == std::nullopt );
  CHECK( utils::load< std::uint8_t >( view, 4 ) == 0x05 );
  CHECK( utils::load< std::uint8_t >( view, 5 ) == std::nullopt );
  CHECK( utils::load< std::uint8_t >( view, 6 ) == std::nullopt );
}

TEST_CASE( "UTF-16 becomes UTF-8" ) {
  CHECK( utils::to_utf8( u"" ).empty( ) );
  CHECK( utils::to_utf8( u"Object" ) == "Object" );
  CHECK( utils::to_utf8( u"\u0416" ) == "\xD0\x96" );
  CHECK( utils::to_utf8( u"\u20AC" ) == "\xE2\x82\xAC" );
  CHECK( utils::to_utf8( u"\U0001F600" ) == "\xF0\x9F\x98\x80" );
}

TEST_CASE( "half of a surrogate pair is replaced" ) {
  std::u16string const high { char16_t { 0xD83D }, u'a' };
  std::u16string const low { u'a', char16_t { 0xDE00 } };
  std::u16string const last { char16_t { 0xD83D } };

  CHECK( utils::to_utf8( high )
         == "\xEF\xBF\xBD"
            "a" );
  CHECK( utils::to_utf8( low ) == "a\xEF\xBF\xBD" );
  CHECK( utils::to_utf8( last ) == "\xEF\xBF\xBD" );
}

TEST_CASE( "a document has its commas and its escapes" ) {
  utils::Json json;

  json.begin_object( );
  json.key( "list" );
  json.begin_array( );
  json.number( -1 );
  json.number( std::uint64_t { 18'446'744'073'709'551'615U } );
  json.string( "a \"quote\", a \\, and a \n" );
  json.null( );
  json.begin_array( );
  json.end_array( );
  json.end_array( );
  json.key( "empty" );
  json.begin_object( );
  json.end_object( );
  json.key( "text" );
  json.string( "\xD0\x96" );
  json.end_object( );

  CHECK( std::move( json ).take( )
         == "{\"list\":[-1,18446744073709551615,"
            "\"a \\\"quote\\\", a \\\\, and a \\u000a\",null,[]],"
            "\"empty\":{},\"text\":\"\xD0\x96\"}\n" );
}
