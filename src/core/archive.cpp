#include "core/dump.hpp"

#include <cstddef>
#include <utility>
#include <vector>

namespace dumper {
  // Puts the types of one kind in, and notes what that changed.
  template < typename Type >
  auto Archive::merge( std::vector< Type > &into, Index &index,
                       std::vector< Type > fresh, Change &change ) const
    -> void {
    for ( auto &type : fresh ) {
      auto const [ known, added ] = index.try_emplace(
        type.path, Place { .position = into.size( ), .dump = dumps_ } );

      if ( added ) {
        into.push_back( std::move( type ) );
        ++change.added;

        continue;
      }

      auto &place = known->second;

      if ( place.dump == dumps_ ) {
        ++change.repeated;

        continue;
      }

      place.dump = dumps_;

      if ( auto &kept = into.at( place.position ); kept != type ) {
        change.replaced.push_back( type.path );

        kept = std::move( type );
      }
    }
  }

  auto Archive::add( Dump fresh ) -> Change {
    Change change;

    ++dumps_;

    merge( all_.classes, classes_, std::move( fresh.classes ), change );
    merge( all_.structs, structs_, std::move( fresh.structs ), change );
    merge( all_.functions, functions_, std::move( fresh.functions ), change );
    merge( all_.enums, enums_, std::move( fresh.enums ), change );

    if ( !is_empty( change ) ) {
      all_.objects    = fresh.objects;
      all_.unreadable = fresh.unreadable;
    }

    return change;
  }
} // namespace dumper
