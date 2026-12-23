#include "core/types.hpp"

#include "core/dump.hpp"
#include "core/objects.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    namespace unreal = sdk::unreal;

    using sdk::Address;

    // A type of the engine nests two properties deep: a map of enumerations.
    // The limit is on the depth, and with it on the number, because a map has
    // two inner properties.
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
        Entry {                    "BoolProperty",             Extra::bit },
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

      for ( auto const &[ name, extra ] : table ) {
        if ( name == type ) {
          return extra;
        }
      }

      return Extra::none;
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

    auto        own   = paths_.of( object.address );
    auto        owned = properties( block->get( layout::properties ) );
    std::string super;

    if ( own.empty( ) || !owned || !refer( super, block->get( layout::super ) )
         || !is_unchanged( object ) ) {
      return std::nullopt;
    }

    return Struct {
      .path       = std::move( own ),
      .super      = std::move( super ),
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

    if ( own.empty( ) || !owned || !is_unchanged( object ) ) {
      return std::nullopt;
    }

    auto const native = block->get( layout::native );

    return Function {
      .path            = std::move( own ),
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

    if ( !block || own.empty( ) ) {
      return std::nullopt;
    }

    auto const count = block->get( layout::count );

    if ( count < 0 || std::cmp_greater( count, longest ) ) {
      return std::nullopt;
    }

    std::vector< std::byte > bytes( static_cast< std::size_t >( count )
                                    * layout::constant::size );

    if ( !sdk::read_memory( block->get( layout::constants ), bytes ) ) {
      return std::nullopt;
    }

    Enum result { .path = std::move( own ), .constants = {} };

    for ( auto const constant :
          utils::records( bytes, layout::constant::size ) ) {
      auto const name  = sdk::load( constant, layout::constant::name );
      auto const value = sdk::load( constant, layout::constant::value );
      auto       text  = name ? paths_.text( *name ) : std::nullopt;

      if ( !text || !value ) {
        return std::nullopt;
      }

      result.constants.emplace_back( std::move( *text ), *value );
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

    Link link {
      .property = {
        .name   = std::move( *name ),
        .type   = std::move( *type ),
        .offset = block->get( layout::offset ),
        .size   = block->get( layout::element_size ),
        .count  = block->get( layout::count ),
        .flags  = block->get( layout::flags ),
        .target = {},
        .meta   = {},
        .bit    = {},
        .inner  = {},
      },
      .next = block->get( layout::next ),
    };

    if ( !extend( link.property, address + layout::size, depth ) ) {
      return std::nullopt;
    }

    return link;
  }

  auto Types::refer( std::string &name, Address object ) -> bool {
    name = paths_.of( object );

    return object == 0 || !name.empty( );
  }

  auto Types::extend( Property &property, Address tail, std::size_t depth )
    -> bool {
    namespace layout = unreal::property::tail;

    auto const extra = extra_of( property.type );

    if ( extra == Extra::none ) {
      return true;
    }

    auto const block = sdk::Block< layout::extent >::at( tail );

    if ( !block ) {
      return false;
    }

    auto const first  = block->get( layout::first );
    auto const second = block->get( layout::second );

    switch ( extra ) {
      case Extra::target :
        return refer( property.target, first );
      case Extra::target_and_meta :
        return refer( property.target, first )
            && refer( property.meta, second );
      case Extra::element :
        return nest( property, first, depth );
      case Extra::key_and_value :
        return nest( property, first, depth )
            && nest( property, second, depth );
      case Extra::enumeration :
        return refer( property.target, second )
            && nest( property, first, depth );
      case Extra::bit :
        if ( block->get( layout::field_mask ) != layout::whole_byte ) {
          property.bit = Bit {
            .byte = block->get( layout::byte_offset ),
            .mask = block->get( layout::byte_mask ),
          };
        }

        return true;
      case Extra::none :
        return true;
    }

    std::unreachable( );
  }

  auto Types::nest( Property &outer, Address inner, std::size_t depth )
    -> bool {
    if ( depth == innermost ) {
      return false;
    }

    auto link = property( inner, depth + 1 );

    if ( !link ) {
      return false;
    }

    outer.inner.push_back( std::move( link->property ) );

    return true;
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
