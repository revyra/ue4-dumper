#include "core/dump.hpp"
#include "core/match.hpp"
#include "sdk/known.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <cstdint>
#include <doctest/doctest.h>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// Each case starts from a type as every game has it and changes one thing, so
// that a row of the tables or a branch of the matcher that is lost is missed
// by a case of its own.
namespace {
  namespace known    = dumper::sdk::unreal::known;
  namespace function = dumper::sdk::unreal::function;
  namespace property = dumper::sdk::unreal::property;

  using dumper::Difference;

  // The checks that the tables are held to tell a row that asks for nothing
  // and one that asks for what cannot be.
  static_assert( !known::is_path( "Vector" ) );
  static_assert( !known::is_struct_row(
    known::Struct { .path = "/Script/Game.Hero", .members = {} } ) );
  static_assert( !known::is_function_row( known::Function {
    .path            = "/Script/Game.Hero.Jump",
    .set             = function::flag::native,
    .clear           = function::flag::native,
    .parameters_size = 0,
    .parameters      = {},
  } ) );
  static_assert( !known::is_enumeration_row(
    known::Enumeration { .path = "/Script/Game.Mood", .first = {} } ) );
  using dumper::Property;

  template < typename Row >
  auto row( std::span< Row const > rows, std::string_view path )
    -> Row const & {
    auto const found = std::ranges::find( rows, path, &Row::path );

    REQUIRE( found != rows.end( ) );

    return *found;
  }

  auto plain( std::string_view name, std::string_view type, std::int32_t offset,
              std::int32_t size ) -> Property {
    return {
      .name   = std::string { name },
      .type   = std::string { type },
      .offset = offset,
      .size   = size,
      .count  = 1,
      .flags  = property::flag::number,
      .target = {},
      .meta   = {},
      .bit    = {},
      .inner  = {},
    };
  }

  auto flag( std::string_view name, std::int32_t offset, std::uint8_t mask )
    -> Property {
    auto made = plain( name, "BoolProperty", offset, 1 );

    if ( mask != 0 ) {
      made.bit = dumper::Bit { .byte = 0, .mask = mask };
    }

    return made;
  }

  auto vector( ) -> dumper::Struct {
    return {
      .path       = "/Script/CoreUObject.Vector",
      .super      = {},
      .size       = 12,
      .alignment  = 4,
      .properties = {
        plain( "X", "FloatProperty", 0, 4 ),
        plain( "Y", "FloatProperty", 4, 4 ),
        plain( "Z", "FloatProperty", 8, 4 ),
      },
    };
  }

  auto filter( ) -> dumper::Struct {
    auto names = plain( "PackageNames", "ArrayProperty", 0, 16 );

    names.inner = { plain( "PackageNames", "NameProperty", 0, 12 ) };

    return {
      .path       = "/Script/CoreUObject.ARFilter",
      .super      = {},
      .size       = 232,
      .alignment  = 8,
      .properties = { std::move( names ), flag( "bRecursivePaths", 224, 0 ) },
    };
  }

  auto actor( ) -> dumper::Struct {
    auto owner = plain( "Owner", "ObjectProperty", 288, 8 );
    auto method
      = plain( "SpawnCollisionHandlingMethod", "EnumProperty", 339, 1 );

    owner.target  = "/Script/Engine.Actor";
    method.target = "/Script/Engine.ESpawnActorCollisionHandlingMethod";
    method.inner  = { plain( "UnderlyingType", "ByteProperty", 0, 1 ) };

    return {
      .path       = "/Script/Engine.Actor",
      .super      = "/Script/CoreUObject.Object",
      .size       = 1024,
      .alignment  = 8,
      .properties = {
        flag( "bOnlyRelevantToOwner", 96, 0x04 ),
        flag( "bAlwaysRelevant", 96, 0x08 ),
        std::move( owner ),
        std::move( method ),
      },
    };
  }

  auto event( ) -> dumper::Function {
    auto entry = plain( "EntryPoint", "IntProperty", 0, 4 );

    entry.flags |= property::flag::parameter;

    return {
      .path            = "/Script/CoreUObject.Object.ExecuteUbergraph",
      .flags           = function::flag::event | function::flag::script_event,
      .native          = 0x1'0000'1000,
      .parameters_size = 4,
      .parameters      = { std::move( entry ) },
    };
  }

  auto axis( ) -> dumper::Enum {
    return {
      .path      = "/Script/CoreUObject.EAxis",
      .constants = {
        { .name = "EAxis::None", .value = 0 },
        { .name = "EAxis::X", .value = 1 },
        { .name = "EAxis::Y", .value = 2 },
        { .name = "EAxis::Z", .value = 3 },
        { .name = "EAxis::EAxis_MAX", .value = 4 },
      },
    };
  }
} // namespace

TEST_CASE( "the types that every game has match their rows" ) {
  using dumper::matches;
  using dumper::mismatch;

  CHECK_FALSE( mismatch( vector( ), row< known::Struct >( known::structs,
                                                          vector( ).path ) )
                 .has_value( ) );
  CHECK_FALSE( mismatch( filter( ), row< known::Struct >( known::structs,
                                                          filter( ).path ) )
                 .has_value( ) );
  CHECK_FALSE(
    mismatch( actor( ), row< known::Struct >( known::classes, actor( ).path ) )
      .has_value( ) );
  CHECK( matches( event( ),
                  row< known::Function >( known::functions, event( ).path ) ) );
  CHECK( matches(
    axis( ), row< known::Enumeration >( known::enumerations, axis( ).path ) ) );
}

TEST_CASE(
  "a struct that is not what its row says differs in its properties" ) {
  auto read = vector( );

  SUBCASE( "another size" ) {
    read.size = 16;
  }

  SUBCASE( "another alignment" ) {
    read.alignment = 8;
  }

  SUBCASE( "a property more" ) {
    read.properties.push_back( plain( "W", "FloatProperty", 12, 4 ) );
  }

  SUBCASE( "a property less" ) {
    read.properties.pop_back( );
  }

  SUBCASE( "the properties in another order" ) {
    std::swap( read.properties.at( 0 ), read.properties.at( 1 ) );
  }

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::structs, read.path ) )
    == Difference::properties );
}

TEST_CASE( "a property that is not what its row says differs as a property" ) {
  auto  read   = vector( );
  auto &second = read.properties.at( 1 );

  SUBCASE( "another name" ) {
    second.name = "W";
  }

  SUBCASE( "another class" ) {
    second.type = "IntProperty";
  }

  SUBCASE( "another offset" ) {
    second.offset = 5;
  }

  SUBCASE( "another size" ) {
    second.size = 8;
  }

  SUBCASE( "more than one element" ) {
    second.count = 2;
  }

  SUBCASE( "without a flag of every number" ) {
    second.flags = property::flag::zero_constructed;
  }

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::structs, read.path ) )
    == Difference::properties );
}

TEST_CASE(
  "a struct that lacks a member of its row differs in its properties" ) {
  auto read = filter( );

  std::erase_if( read.properties, []( Property const &member ) -> bool {
    return member.name == "PackageNames";
  } );

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::structs, read.path ) )
    == Difference::properties );
}

TEST_CASE( "a container of another element differs in what it refers to" ) {
  auto  read  = filter( );
  auto &names = read.properties.at( 0 );

  SUBCASE( "an element of another class" ) {
    names.inner.front( ).type = "StrProperty";
  }

  SUBCASE( "an element of another size" ) {
    names.inner.front( ).size = 8;
  }

  SUBCASE( "two elements" ) {
    names.inner.push_back( names.inner.front( ) );
  }

  SUBCASE( "no element" ) {
    names.inner.clear( );
  }

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::structs, read.path ) )
    == Difference::targets );
}

TEST_CASE( "a property of another target differs in what it refers to" ) {
  auto  read   = actor( );
  auto &owner  = read.properties.at( 2 );
  auto &method = read.properties.at( 3 );

  SUBCASE( "an owner of another class" ) {
    owner.target = "/Script/Engine.Pawn";
  }

  SUBCASE( "an owner of no class" ) {
    owner.target.clear( );
  }

  SUBCASE( "another enumeration" ) {
    method.target = "/Script/Engine.ENetRole";
  }

  SUBCASE( "an enumeration over another integer" ) {
    method.inner.front( ).type = "IntProperty";
  }

  SUBCASE( "an enumeration over a byte of another size" ) {
    method.inner.front( ).size = 4;
  }

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::classes, read.path ) )
    == Difference::targets );
}

TEST_CASE( "flags that do not have a byte each differ in their bits" ) {
  auto read = filter( );

  SUBCASE( "no flag" ) {
    read.properties.pop_back( );
  }

  SUBCASE( "a flag of a bit field" ) {
    read.properties.back( ).bit = dumper::Bit { .byte = 0, .mask = 1 };
  }

  SUBCASE( "a flag of two bytes" ) {
    read.properties.back( ).size = 2;
  }

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::structs, read.path ) )
    == Difference::bits );
}

TEST_CASE( "flags that do not share a byte bit by bit differ in their bits" ) {
  auto  read   = actor( );
  auto &second = read.properties.at( 1 );

  SUBCASE( "one flag alone" ) {
    read.properties.erase( read.properties.begin( ) );
  }

  SUBCASE( "two flags of one bit" ) {
    second.bit = dumper::Bit { .byte = 0, .mask = 0x04 };
  }

  SUBCASE( "a flag of two bits" ) {
    second.bit = dumper::Bit { .byte = 0, .mask = 0x18 };
  }

  SUBCASE( "a flag in another byte" ) {
    second.bit = dumper::Bit { .byte = 1, .mask = 0x08 };
  }

  CHECK(
    dumper::mismatch( read, row< known::Struct >( known::classes, read.path ) )
    == Difference::bits );
}

TEST_CASE( "a function that is not what its row says does not match" ) {
  auto read = event( );

  SUBCASE( "without a flag that it has" ) {
    read.flags = function::flag::script_event;
  }

  SUBCASE( "with a flag that it lacks" ) {
    read.flags |= function::flag::native;
  }

  SUBCASE( "another size of parameters" ) {
    read.parameters_size = 8;
  }

  SUBCASE( "a parameter more" ) {
    read.parameters.push_back( plain( "Other", "IntProperty", 4, 4 ) );
  }

  SUBCASE( "no parameter" ) {
    read.parameters.clear( );
  }

  SUBCASE( "a parameter without the flag of one" ) {
    read.parameters.front( ).flags = property::flag::number;
  }

  CHECK_FALSE( dumper::matches(
    read, row< known::Function >( known::functions, read.path ) ) );
}

TEST_CASE( "an enumeration that is not what its row says does not match" ) {
  auto read = axis( );

  SUBCASE( "another name" ) {
    read.constants.at( 2 ).name = "EAxis::W";
  }

  SUBCASE( "another value" ) {
    read.constants.at( 2 ).value = 7;
  }

  SUBCASE( "too few constants" ) {
    read.constants.resize( 3 );
  }

  CHECK_FALSE( dumper::matches(
    read, row< known::Enumeration >( known::enumerations, read.path ) ) );
}
