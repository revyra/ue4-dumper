#include "core/dump.hpp"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    using Index = std::unordered_map< std::string, std::size_t >;

    // Puts the types of one kind in, and notes what that changed.
    template < typename Type >
    auto merge( std::vector< Type > &into, Index &index,
                std::vector< Type > fresh, Change &change ) -> void {
      for ( auto &type : fresh ) {
        auto const [ known, added ]
          = index.try_emplace( type.path, into.size( ) );

        if ( added ) {
          into.push_back( std::move( type ) );
          ++change.added;
        } else if ( auto &kept = into.at( known->second ); kept != type ) {
          change.replaced.push_back( type.path );

          kept = std::move( type );
        } else {
          // The engine says about the type what it said before.
        }
      }
    }
  } // namespace

  auto Archive::add( Dump fresh ) -> Change {
    Change change;

    all_.objects    = fresh.objects;
    all_.unreadable = fresh.unreadable;

    merge( all_.classes, classes_, std::move( fresh.classes ), change );
    merge( all_.structs, structs_, std::move( fresh.structs ), change );
    merge( all_.functions, functions_, std::move( fresh.functions ), change );
    merge( all_.enums, enums_, std::move( fresh.enums ), change );

    return change;
  }
} // namespace dumper
