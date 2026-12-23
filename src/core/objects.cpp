#include "core/objects.hpp"

#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace dumper {
  namespace unreal = sdk::unreal;

  auto read_object( sdk::Address address ) -> std::optional< Object > {
    auto const block = sdk::Block< unreal::object::size >::at( address );

    if ( !block ) {
      return std::nullopt;
    }

    auto const flags = block->get( unreal::object::flags );

    return Object {
      .address    = address,
      .type       = block->get( unreal::object::type ),
      .name       = block->get( unreal::object::name ),
      .outer      = block->get( unreal::object::outer ),
      .index      = block->get( unreal::object::index ),
      .is_default = ( flags & unreal::object::class_default ) != 0,
    };
  }

  auto read_slot( std::size_t slot, sdk::Address object, std::uint32_t flags )
    -> std::optional< Object > {
    if ( ( flags & unreal::object_array::item::unreachable ) != 0 ) {
      return std::nullopt;
    }

    auto const read = read_object( object );

    if ( !read || !std::cmp_equal( read->index, slot ) ) {
      return std::nullopt;
    }

    return read;
  }

  auto read_chunks( sdk::Address array ) -> std::optional< Chunks > {
    namespace layout = unreal::object_array;

    auto const head = sdk::Block< layout::extent >::at( array );

    if ( !head ) {
      return std::nullopt;
    }

    auto const count = head->get( layout::count );
    auto const table = head->get( layout::chunks );

    if ( count <= 0 || count > head->get( layout::capacity ) || table == 0 ) {
      return std::nullopt;
    }

    return Chunks {
      .table = table,
      .total = static_cast< std::size_t >( count ),
    };
  }
} // namespace dumper
