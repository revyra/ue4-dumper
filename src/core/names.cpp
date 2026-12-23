#include "core/names.hpp"

#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"
#include "utils/utf.hpp"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    namespace pool  = sdk::unreal::name_pool;
    namespace entry = sdk::unreal::name_pool::entry;

    using Bytes = std::span< std::byte const >;

    // A text of single bytes holds the first 256 code points, one in a byte.
    auto widen( Bytes text ) -> std::u16string {
      return text | std::views::transform( []( std::byte symbol ) -> char16_t {
               return std::to_integer< char16_t >( symbol );
             } )
           | std::ranges::to< std::u16string >( );
    }

    auto units( Bytes text ) -> std::u16string {
      return utils::records< sizeof( char16_t ) >( text )
           | std::views::transform(
               []( std::span< std::byte const, sizeof( char16_t ) > unit )
                 -> char16_t {
                 return utils::from_bytes< char16_t >( unit );
               } )
           | std::ranges::to< std::u16string >( );
    }
  } // namespace

  auto Names::text( sdk::unreal::Name name ) -> std::optional< std::string > {
    auto known = texts_.find( name.display );

    if ( known == texts_.end( ) ) {
      auto read = decode( name.display );

      if ( !read ) {
        return std::nullopt;
      }

      known = texts_.emplace( name.display, std::move( *read ) ).first;
    }

    if ( name.number == 0 ) {
      return known->second;
    }

    return std::format( "{}_{}", known->second, name.number - 1 );
  }

  auto Names::has_block( std::uint32_t block ) -> bool {
    // The pool grows, so a block behind the last one seen is asked for again.
    if ( block > last_block_ ) {
      last_block_
        = sdk::read( pool_, pool::current_block ).value_or( last_block_ );
    }

    return block <= last_block_;
  }

  auto Names::decode( std::uint32_t identifier )
    -> std::optional< std::string > {
    auto const number = identifier >> pool::shift;

    if ( !has_block( number ) ) {
      return std::nullopt;
    }

    auto const block = sdk::read< sdk::Address >(
      pool_ + pool::blocks + ( sizeof( sdk::Address ) * number ) );

    if ( !block || *block == 0 ) {
      return std::nullopt;
    }

    auto const place = identifier & ( ( 1U << pool::shift ) - 1U );
    auto const start = *block + ( pool::stride * place );

    // What the block has left from the place on. An entry that would go on
    // behind it is no entry: there the memory is no longer the pool.
    auto const room = pool::block_size - ( pool::stride * place );

    if ( room < entry::text ) {
      return std::nullopt;
    }

    auto const header = sdk::read( start, entry::header );

    if ( !header ) {
      return std::nullopt;
    }

    bool const        wide   = ( *header & entry::wide ) != 0;
    std::size_t const length = *header >> 1U;
    std::size_t const size   = wide ? length * sizeof( char16_t ) : length;

    if ( length > pool::longest || size > room - entry::text ) {
      return std::nullopt;
    }

    std::vector< std::byte > text( size );

    if ( !sdk::read_memory( start + entry::text, text ) ) {
      return std::nullopt;
    }

    return utils::to_utf8( wide ? units( text ) : widen( text ) );
  }
} // namespace dumper
