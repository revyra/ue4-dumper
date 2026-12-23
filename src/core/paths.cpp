#include "core/paths.hpp"

#include "core/objects.hpp"
#include "sdk/memory.hpp"

#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace dumper {
  auto Paths::header( sdk::Address address ) const -> std::optional< Object > {
    auto const known = headers_.find( address );

    return known == headers_.end( ) ? read_object( address )
                                    : std::optional { known->second };
  }

  auto Paths::of( sdk::Address address ) -> std::optional< std::string > {
    std::vector< std::pair< sdk::Address, std::string > > chain;
    std::string                                           result;

    // Outwards, up to the first object whose path is known already.
    for ( sdk::Address current = address; current != 0; ) {
      if ( auto const known = paths_.find( current ); known != paths_.end( ) ) {
        result = known->second;

        break;
      }

      auto const object = header( current );
      auto       name   = object ? text( object->name ) : std::nullopt;

      if ( !name || chain.size( ) == deepest ) {
        return std::nullopt;
      }

      chain.emplace_back( current, std::move( *name ) );

      current = object->outer;
    }

    for ( auto const &[ object, name ] : chain | std::views::reverse ) {
      result = result.empty( ) ? name : std::format( "{}.{}", result, name );

      paths_.emplace( object, result );
    }

    // An object whose names are all empty has no path to be told by.
    if ( result.empty( ) && address != 0 ) {
      return std::nullopt;
    }

    return result;
  }
} // namespace dumper
