#pragma once

#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <vector>

// The array of all objects of the engine, read one object at a time.
namespace dumper {
  // What every object starts with.
  struct Object {
    sdk::Address      address = 0;
    sdk::Address      type    = 0;
    sdk::unreal::Name name {};
    sdk::Address      outer = 0;

    // The number of the slot of the array that the object says it is in.
    std::int32_t index = 0;

    // Whether it holds the default values of its class. Such an object is of
    // the class that it stands for, so the default object of the class of
    // functions looks like a function and is none.
    bool is_default = false;

    friend auto operator== ( Object const &, Object const & ) -> bool = default;
  };

  // There is none when the object cannot be read.
  [[nodiscard]] auto read_object( sdk::Address address )
    -> std::optional< Object >;

  // The object that a slot of the array names, with the flags that the slot
  // has for it. There is none when the collector has its mark on the object,
  // because it may be about to destroy it; when the object is not there; and
  // when it says that it is in another slot, because then it is not the object
  // that this slot named.
  [[nodiscard]] auto read_slot( std::size_t slot, sdk::Address object,
                                std::uint32_t flags )
    -> std::optional< Object >;

  // How many objects the array named and gave, and how many it named and did
  // not give.
  struct Counts {
    std::size_t read       = 0;
    std::size_t unreadable = 0;
  };

  // Where the array has its chunks, and how many objects it names.
  struct Chunks {
    sdk::Address table = 0;
    std::size_t  total = 0;
  };

  // There is none when the array cannot be read, or names no object.
  [[nodiscard]] auto read_chunks( sdk::Address array )
    -> std::optional< Chunks >;

  // Shows the objects that the items of one chunk point to. `first` is the
  // number of the slot that the chunk starts with, and `items` is the room for
  // its items.
  template < std::invocable< Object const & > Visit >
  auto read_chunk( sdk::Address chunk, std::size_t first,
                   std::span< std::byte > items, Counts &counts, Visit &visit )
    -> void {
    namespace item = sdk::unreal::object_array::item;

    if ( chunk == 0 || !sdk::read_memory( chunk, items ) ) {
      counts.unreadable += items.size( ) / item::size;

      return;
    }

    for ( auto const [ slot, bytes ] : std::views::zip(
            std::views::iota( first ), utils::records( items, item::size ) ) ) {
      auto const object = sdk::load( bytes, item::object ).value_or( 0 );
      auto const flags  = sdk::load( bytes, item::flags ).value_or( 0 );

      // A slot is empty after its object is gone, and the engine marks an
      // object before it destroys it.
      if ( object == 0 || ( flags & item::pending_kill ) != 0 ) {
        continue;
      }

      if ( auto const read = read_slot( slot, object, flags ) ) {
        ++counts.read;

        visit( *read );
      } else {
        ++counts.unreadable;
      }
    }
  }

  // Shows each object of the array to `visit` as it is read, and keeps none: a
  // program has millions of objects, and a few in a hundred of them describe a
  // type. There is no answer when the array cannot be read.
  template < std::invocable< Object const & > Visit >
  auto read_objects( sdk::Address array, Visit visit )
    -> std::optional< Counts > {
    namespace layout = sdk::unreal::object_array;

    auto const chunks = read_chunks( array );

    if ( !chunks ) {
      return std::nullopt;
    }

    Counts counts;
    auto   left = chunks->total;

    // The items of one chunk at a time, each chunk in the same bytes.
    std::vector< std::byte > items( std::min( left, layout::chunk_length )
                                    * layout::item::size );

    for ( sdk::Address place  = chunks->table; left > 0;
          place              += sizeof( sdk::Address ) ) {
      auto const length = std::min( left, layout::chunk_length );
      auto const chunk  = sdk::read( place, sdk::Field< sdk::Address, 0 > {} );

      read_chunk( chunk.value_or( 0 ), chunks->total - left,
                  std::span { items }.first( length * layout::item::size ),
                  counts, visit );

      left -= length;
    }

    return counts;
  }
} // namespace dumper
