#include "core/match.hpp"

#include "core/dump.hpp"
#include "sdk/known.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    namespace known = sdk::unreal::known;

    // Whether the property is the member by what a property has of its own.
    auto is_member( Property const &property, known::Member const &member )
      -> bool {
      return property.name == member.name && property.type == member.type
          && ( !member.offset || property.offset == *member.offset )
          && ( !member.size
               || ( property.size == *member.size && property.count == 1 ) )
          && ( property.flags & member.flags ) == member.flags;
    }

    // Whether the property refers to what the member refers to.
    auto refers_alike( Property const &property, known::Member const &member )
      -> bool {
      if ( member.target && property.target != *member.target ) {
        return false;
      }

      if ( !member.inner ) {
        return true;
      }

      return property.inner.size( ) == 1
          && property.inner.front( ).type == member.inner->type
          && property.inner.front( ).size == member.inner->size;
    }

    // The properties that stand for some members, one for each, in the order
    // of the members.
    using Paired = std::vector< std::reference_wrapper< Property const > >;

    // The properties as they stand, when the members are all that there may
    // be. None when there are more or fewer.
    auto in_place( std::span< Property const >      properties,
                   std::span< known::Member const > members )
      -> std::optional< Paired > {
      if ( properties.size( ) != members.size( ) ) {
        return std::nullopt;
      }

      return properties | std::ranges::to< Paired >( );
    }

    // The property of each member by its name. None when a member has none.
    auto by_name( std::span< Property const >      properties,
                  std::span< known::Member const > members )
      -> std::optional< Paired > {
      Paired found;

      for ( auto const &member : members ) {
        auto const place
          = std::ranges::find( properties, member.name, &Property::name );

        if ( place == properties.end( ) ) {
          return std::nullopt;
        }

        found.emplace_back( *place );
      }

      return found;
    }

    auto flags_of( Struct const &read ) {
      return read.properties
           | std::views::filter( []( Property const &property ) -> bool {
               return property.type == sdk::unreal::property_class::boolean;
             } );
    }

    auto has_whole_flags( Struct const &read ) -> bool {
      // A view that filters looks for its first element when it is asked, and
      // keeps it, so it is not constant.
      auto flags = flags_of( read );

      return !flags.empty( )
          && std::ranges::all_of( flags, []( Property const &flag ) -> bool {
               return flag.size == 1 && !flag.bit.has_value( );
             } );
    }

    auto has_shared_flags( Struct const &read ) -> bool {
      // Where a flag of a bit field is: the offset and the bit.
      using Place = std::pair< std::int32_t, std::uint8_t >;

      std::vector< Place > places;

      for ( auto const &flag : flags_of( read ) ) {
        if ( !flag.bit ) {
          continue;
        }

        // The bit fields are of one byte, so the byte of a flag is the one at
        // its offset.
        if ( flag.size != 1 || flag.bit->byte != 0
             || !std::has_single_bit( flag.bit->mask ) ) {
          return false;
        }

        places.emplace_back( flag.offset, flag.bit->mask );
      }

      std::ranges::sort( places );

      return places.size( ) > 1
          && std::ranges::adjacent_find( places ) == places.end( );
    }

    auto keeps_flags( Struct const &read, known::Flags flags ) -> bool {
      switch ( flags ) {
        case known::Flags::unasked :
          return true;
        case known::Flags::whole :
          return has_whole_flags( read );
        case known::Flags::shared :
          return has_shared_flags( read );
      }

      std::unreachable( );
    }
  } // namespace

  auto mismatch( Struct const &read, known::Struct const &expected )
    -> std::optional< DumpError > {
    auto const found = expected.exact
                       ? in_place( read.properties, expected.members )
                       : by_name( read.properties, expected.members );

    if ( !found || ( expected.size && read.size != *expected.size )
         || ( expected.alignment && read.alignment != *expected.alignment )
         || !std::ranges::equal( *found, expected.members, is_member ) ) {
      return DumpError::properties_differ;
    }

    if ( !std::ranges::equal( *found, expected.members, refers_alike ) ) {
      return DumpError::targets_differ;
    }

    if ( !keeps_flags( read, expected.flags ) ) {
      return DumpError::bits_differ;
    }

    return std::nullopt;
  }

  auto matches( Function const &read, known::Function const &expected )
    -> bool {
    auto const found = in_place( read.parameters, expected.parameters );

    return found
        && ( read.flags & ( expected.set | expected.clear ) ) == expected.set
        && read.parameters_size == expected.parameters_size
        && std::ranges::equal( *found, expected.parameters, is_member )
        && std::ranges::equal( *found, expected.parameters, refers_alike );
  }

  auto matches( Enum const &read, known::Enumeration const &expected ) -> bool {
    return std::ranges::starts_with(
      read.constants, expected.first,
      []( Constant const &constant, known::Constant const &known ) -> bool {
        return constant.name == known.name && constant.value == known.value;
      } );
  }
} // namespace dumper
