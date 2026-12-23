#include "core/types.hpp"

#include "core/dump.hpp"
#include "core/objects.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    namespace unreal = sdk::unreal;

    using sdk::Address;

    // A type of the engine nests two properties deep: a map of enumerations.
    // The limit leaves room above that and still bounds the number, because a
    // map has two inner properties.
    constexpr std::size_t innermost = 6;

    // No struct has this many properties, and no enumeration this many
    // constants.
    constexpr std::size_t longest = 0x1'0000;

    // What a class of properties keeps behind the members that all share.
    enum class Extra : std::uint8_t {
      none,
      target,
      target_and_meta,
      element,
      key_and_value,
      enumeration,
      bit,
    };

    auto extra_of( std::string_view type ) -> Extra {
      using Entry = std::pair< std::string_view, Extra >;

      static constexpr std::array table {
        Entry {                   "ArrayProperty",         Extra::element },
        Entry {   unreal::property_class::boolean,             Extra::bit },
        Entry {                    "ByteProperty",          Extra::target },
        Entry {                   "ClassProperty", Extra::target_and_meta },
        Entry {                "DelegateProperty",          Extra::target },
        Entry {                    "EnumProperty",     Extra::enumeration },
        Entry {               "InterfaceProperty",          Extra::target },
        Entry {              "LazyObjectProperty",          Extra::target },
        Entry {                     "MapProperty",   Extra::key_and_value },
        Entry {       "MulticastDelegateProperty",          Extra::target },
        Entry { "MulticastInlineDelegateProperty",          Extra::target },
        Entry { "MulticastSparseDelegateProperty",          Extra::target },
        Entry {                  "ObjectProperty",          Extra::target },
        Entry {                     "SetProperty",         Extra::element },
        Entry {               "SoftClassProperty", Extra::target_and_meta },
        Entry {              "SoftObjectProperty",          Extra::target },
        Entry {                  "StructProperty",          Extra::target },
        Entry {              "WeakObjectProperty",          Extra::target },
      };

      // In order, and so each class once: of two rows for one class the
      // second would never be found.
      static_assert( std::ranges::is_sorted( table, std::ranges::less_equal {},
                                             &Entry::first ) );

      auto const *const found = std::ranges::find( table, type, &Entry::first );

      return found == table.end( ) ? Extra::none : found->second;
    }

    // Whether the object is still the one that the array had. The engine
    // destroys objects while they are read and puts others in their place, so
    // what was read of an object counts only when this holds afterwards.
    auto is_unchanged( Object const &object ) -> bool {
      return read_object( object.address ) == object;
    }
  } // namespace

  auto Types::structure( Object const &object ) -> std::optional< Struct > {
    namespace layout = unreal::structure;

    auto const block = sdk::Block< layout::size >::at( object.address );

    if ( !block ) {
      return std::nullopt;
    }

    auto own   = paths_.of( object.address );
    auto owned = properties( block->get( layout::properties ) );
    auto super = paths_.of( block->get( layout::super ) );

    if ( !own || !owned || !super || !is_unchanged( object ) ) {
      return std::nullopt;
    }

    return Struct {
      .path       = std::move( *own ),
      .super      = std::move( *super ),
      .size       = block->get( layout::properties_size ),
      .alignment  = block->get( layout::alignment ),
      .properties = std::move( *owned ),
    };
  }

  auto Types::function( Object const &object ) -> std::optional< Function > {
    namespace layout = unreal::function;

    auto const block = sdk::Block< layout::size >::at( object.address );

    if ( !block ) {
      return std::nullopt;
    }

    auto own   = paths_.of( object.address );
    auto owned = properties( block->get( unreal::structure::properties ) );

    if ( !own || !owned || !is_unchanged( object ) ) {
      return std::nullopt;
    }

    auto const native = block->get( layout::native );

    return Function {
      .path            = std::move( *own ),
      .flags           = block->get( layout::flags ),
      .native          = native == 0 ? 0 : native - slide_,
      .parameters_size = block->get( layout::parameters_size ),
      .parameters      = std::move( *owned ),
    };
  }

  auto Types::enumeration( Object const &object ) -> std::optional< Enum > {
    namespace layout = unreal::enumeration;

    auto const block = sdk::Block< layout::extent >::at( object.address );
    auto       own   = paths_.of( object.address );

    if ( !block || !own ) {
      return std::nullopt;
    }

    auto const count = block->get( layout::count );

    if ( count < 0 || std::cmp_greater( count, longest ) ) {
      return std::nullopt;
    }

    auto const bytes = sdk::read_bytes( block->get( layout::constants ),
                                        static_cast< std::size_t >( count )
                                          * layout::constant::size );

    if ( !bytes ) {
      return std::nullopt;
    }

    Enum result { .path = std::move( *own ), .constants = {} };

    for ( auto const constant :
          utils::records< layout::constant::size >( *bytes ) ) {
      auto text = paths_.text( sdk::load( constant, layout::constant::name ) );

      if ( !text ) {
        return std::nullopt;
      }

      result.constants.emplace_back(
        std::move( *text ), sdk::load( constant, layout::constant::value ) );
    }

    if ( !is_unchanged( object ) ) {
      return std::nullopt;
    }

    return result;
  }

  auto Types::properties( Address first )
    -> std::optional< std::vector< Property > > {
    std::vector< Property > result;

    for ( Address current = first; current != 0; ) {
      auto link = property( current, 0 );

      if ( !link || result.size( ) == longest ) {
        return std::nullopt;
      }

      result.push_back( std::move( link->property ) );

      current = link->next;
    }

    return result;
  }

  auto Types::property( Address address, std::size_t depth )
    -> std::optional< Link > {
    namespace layout = unreal::property;

    auto const block = sdk::Block< layout::size >::at( address );

    if ( !block ) {
      return std::nullopt;
    }

    auto name = paths_.text( block->get( layout::name ) );
    auto type = property_class( block->get( layout::type ) );

    if ( !name || !type ) {
      return std::nullopt;
    }

    auto own = tail( *type, address + layout::size, depth );

    if ( !own ) {
      return std::nullopt;
    }

    return Link {
      .property = {
        .name   = std::move( *name ),
        .type   = std::move( *type ),
        .offset = block->get( layout::offset ),
        .size   = block->get( layout::element_size ),
        .count  = block->get( layout::count ),
        .flags  = block->get( layout::flags ),
        .target = std::move( own->target ),
        .meta   = std::move( own->meta ),
        .bit    = own->bit,
        .inner  = std::move( own->inner ),
      },
      .next = block->get( layout::next ),
    };
  }

  auto Types::tail( std::string_view type, Address place, std::size_t depth )
    -> std::optional< Tail > {
    namespace layout = unreal::property::tail;

    auto const extra = extra_of( type );

    if ( extra == Extra::none ) {
      return Tail {};
    }

    auto const block = sdk::Block< layout::extent >::at( place );

    if ( !block ) {
      return std::nullopt;
    }

    auto const first  = block->get( layout::first );
    auto const second = block->get( layout::second );

    // Each is there until its class asks for it and it cannot be had.
    std::optional        target { std::string {} };
    std::optional        meta { std::string {} };
    std::optional        inner { std::vector< Property > {} };
    std::optional< Bit > bit;

    switch ( extra ) {
      case Extra::target :
        target = paths_.of( first );

        break;
      case Extra::target_and_meta :
        target = paths_.of( first );
        meta   = paths_.of( second );

        break;
      case Extra::element :
        inner = nest( std::array { first }, depth );

        break;
      case Extra::key_and_value :
        inner = nest( std::array { first, second }, depth );

        break;
      case Extra::enumeration :
        target = paths_.of( second );
        inner  = nest( std::array { first }, depth );

        break;
      case Extra::bit :
        if ( block->get( layout::field_mask ) != layout::whole_byte ) {
          bit = Bit {
            .byte = block->get( layout::byte_offset ),
            .mask = block->get( layout::byte_mask ),
          };
        }

        break;
      case Extra::none :
        break;
    }

    if ( !target || !meta || !inner ) {
      return std::nullopt;
    }

    return Tail {
      .target = std::move( *target ),
      .meta   = std::move( *meta ),
      .bit    = bit,
      .inner  = std::move( *inner ),
    };
  }

  auto Types::nest( std::span< Address const > places, std::size_t depth )
    -> std::optional< std::vector< Property > > {
    if ( depth == innermost ) {
      return std::nullopt;
    }

    std::vector< Property > result;

    for ( auto const place : places ) {
      auto link = property( place, depth + 1 );

      if ( !link ) {
        return std::nullopt;
      }

      result.push_back( std::move( link->property ) );
    }

    return result;
  }

  auto Types::property_class( Address address )
    -> std::optional< std::string > {
    if ( auto const known = property_classes_.find( address );
         known != property_classes_.end( ) ) {
      return known->second;
    }

    auto const name = sdk::read( address, unreal::property_class::name );
    auto       text = name ? paths_.text( *name ) : std::nullopt;

    if ( text ) {
      property_classes_.emplace( address, *text );
    }

    return text;
  }
} // namespace dumper
