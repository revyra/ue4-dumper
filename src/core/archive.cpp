#include "core/dump.hpp"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    using Index = std::unordered_map< std::string, std::size_t >;

    // Puts the types of one kind in, and says how many of them the list did
    // not have as they are now.
    template < typename Type >
    auto merge( std::vector< Type > &into, Index &index,
                std::vector< Type > fresh ) -> std::size_t {
      std::size_t changed = 0;

      for ( auto &type : fresh ) {
        auto const [ known, added ]
          = index.try_emplace( type.path, into.size( ) );

        if ( added ) {
          into.push_back( std::move( type ) );
          ++changed;
        } else if ( auto &kept = into.at( known->second ); kept != type ) {
          kept = std::move( type );
          ++changed;
        } else {
          // The engine says about the type what it said before.
        }
      }

      return changed;
    }
  } // namespace

  auto Archive::add( Dump fresh ) -> std::size_t {
    all_.objects    = fresh.objects;
    all_.unreadable = fresh.unreadable;

    return merge( all_.classes, classes_, std::move( fresh.classes ) )
         + merge( all_.structs, structs_, std::move( fresh.structs ) )
         + merge( all_.functions, functions_, std::move( fresh.functions ) )
         + merge( all_.enums, enums_, std::move( fresh.enums ) );
  }
} // namespace dumper
