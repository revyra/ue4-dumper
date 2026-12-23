#include "fake/world.hpp"

#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace dumper::fake {
  static_assert( World::type_size >= sdk::unreal::function::size );

  namespace {
    namespace unreal = sdk::unreal;

    constexpr std::size_t  item_count = 256;
    constexpr std::int32_t capacity   = std::int32_t { item_count };
    constexpr std::size_t  block_size = unreal::name_pool::block_size;

    // What lies behind the block of names and can be read as well, so that a
    // name that goes on behind the block is one that the pool must refuse.
    constexpr std::size_t slack = 2 * unreal::name_pool::longest;

    constexpr sdk::Field< Address, 0 > pointer;

    // A test that reads back what it wrote has a world that is broken.
    template < utils::Plain Type, std::size_t Offset >
    auto get( Address structure, sdk::Field< Type, Offset > member ) -> Type {
      auto const value = sdk::read( structure, member );

      if ( !value ) {
        throw std::logic_error { "the world points outside of itself" };
      }

      return *value;
    }
  } // namespace

  World::World( Objects objects, Names names, Address code ) :
    array_ { reinterpret_cast< Address >( objects.data( ) ) },
    items_ { allocate( item_count * unreal::object_array::item::size ) },
    block_ { allocate( block_size + slack ) } {
    std::ranges::fill( objects, std::byte { 0 } );
    std::ranges::fill( names, std::byte { 0 } );

    auto const table = allocate( sizeof( Address ) );

    put( table, pointer, items_ );
    put( array_, unreal::object_array::chunks, table );
    put( array_, unreal::object_array::capacity, capacity );
    put( reinterpret_cast< Address >( names.data( ) )
           + unreal::name_pool::blocks,
         pointer, block_ );

    // The first name of an engine is the one of no name.
    name( "None" );

    core_.package = add_package( "/Script/CoreUObject" );

    // The class of classes is its own class, and it extends a class that
    // exists only after it.
    core_.type
      = add_struct( 0, "Class", core_.package, 0, std::int32_t { type_size } );

    put( core_.type, unreal::object::type, core_.type );

    core_.object = add_struct( core_.type, "Object", core_.package, 0,
                               std::int32_t { unreal::object::size } );
    core_.field  = add_struct( core_.type, "Field", core_.package, core_.object,
                               std::int32_t { unreal::field::size } );
    core_.structure
      = add_struct( core_.type, "Struct", core_.package, core_.field,
                    std::int32_t { unreal::structure::size } );

    put( core_.type, unreal::structure::super, core_.structure );

    core_.script_struct = add_struct( core_.type, "ScriptStruct", core_.package,
                                      core_.structure, 0xC8 );
    core_.function
      = add_struct( core_.type, "Function", core_.package, core_.structure,
                    std::int32_t { unreal::function::size } );
    core_.enumeration
      = add_struct( core_.type, "Enum", core_.package, core_.field, 0x68 );

    put(
      core_.package, unreal::object::type,
      add_struct( core_.type, "Package", core_.package, core_.object, 0x80 ) );

    add_known( code );
  }

  auto World::add_known( Address code ) -> void {
    namespace flag = unreal::property::flag;

    core_.vector
      = add_struct( core_.script_struct, "Vector", core_.package, 0, 12 );

    put( core_.vector, unreal::structure::alignment, 4 );

    using Member = std::pair< std::string_view, std::int32_t >;

    static constexpr std::array members {
      Member { "X", 0 },
      Member { "Y", 4 },
      Member { "Z", 8 },
    };

    for ( auto const &[ name, offset ] : members ) {
      put( add_property( core_.vector, "FloatProperty", name, offset, 4 ),
           unreal::property::flags, flag::number );
    }

    core_.default_object = add_object( core_.object, name( "Default__Object" ),
                                       core_.package, unreal::object::size );

    put( core_.default_object, unreal::object::flags,
         unreal::object::class_default | 0x21U );

    core_.event
      = add_struct( core_.function, "ExecuteUbergraph", core_.object, 0, 0 );
    core_.entry_point
      = add_property( core_.event, "IntProperty", "EntryPoint", 0, 4 );

    put( core_.entry_point, unreal::property::flags,
         flag::number | flag::parameter );
    put( core_.event, unreal::function::flags,
         unreal::function::flag::event | unreal::function::flag::script_event );
    put( core_.event, unreal::function::parameters_size, 4 );
    put( core_.event, unreal::function::native, code );

    constexpr std::array axes {
      Constant {      "EAxis::None", 0 },
       Constant {         "EAxis::X", 1 },
      Constant {         "EAxis::Y", 2 },
       Constant {         "EAxis::Z", 3 },
      Constant { "EAxis::EAxis_MAX", 4 },
    };

    core_.axis = add_enum( "EAxis", core_.package, axes );

    add_filter( );
    add_actor( );
  }

  auto World::add_filter( ) -> void {
    namespace tail = unreal::property::tail;

    core_.filter
      = add_struct( core_.script_struct, "ARFilter", core_.package, 0, 0xE8 );
    core_.list
      = add_property( core_.filter, "ArrayProperty", "PackageNames", 0, 16 );

    put( core_.list + unreal::property::size, tail::first,
         make_property( "NameProperty", "PackageNames", 0,
                        std::int32_t { sizeof( unreal::Name ) } ) );

    core_.whole_flag = add_property( core_.filter, "BoolProperty",
                                     "bRecursivePaths", 0xE0, 1 );

    put( core_.whole_flag + unreal::property::size, tail::byte_mask, 0x01 );
    put( core_.whole_flag + unreal::property::size, tail::field_mask,
         tail::whole_byte );
  }

  auto World::add_actor( ) -> void {
    namespace tail = unreal::property::tail;

    auto const package = add_package( "/Script/Engine" );

    core_.actor
      = add_struct( core_.type, "Actor", package, core_.object, 0x400 );

    using Flag = std::pair< std::string_view, std::uint8_t >;

    static constexpr std::array flags {
      Flag { "bOnlyRelevantToOwner", 0x04 },
      Flag {      "bAlwaysRelevant", 0x08 },
    };

    for ( auto const &[ name, mask ] : flags ) {
      core_.bit_flag
        = add_property( core_.actor, "BoolProperty", name, 0x60, 1 );

      put( core_.bit_flag + unreal::property::size, tail::byte_mask, mask );
      put( core_.bit_flag + unreal::property::size, tail::field_mask, mask );
    }

    core_.owner
      = add_property( core_.actor, "ObjectProperty", "Owner", 0x120, 8 );
    core_.method = add_property( core_.actor, "EnumProperty",
                                 "SpawnCollisionHandlingMethod", 0x153, 1 );

    put( core_.owner + unreal::property::size, tail::first, core_.actor );
    put( core_.method + unreal::property::size, tail::first,
         make_property( "ByteProperty", "UnderlyingType", 0, 1 ) );
    put( core_.method + unreal::property::size, tail::second,
         add_enum( "ESpawnActorCollisionHandlingMethod", package, {} ) );
  }

  auto World::plant( std::uint16_t place, std::uint16_t length ) const
    -> unreal::Name {
    put( block_ + ( unreal::name_pool::stride * place ),
         unreal::name_pool::entry::header,
         static_cast< std::uint16_t >(
           length << unreal::name_pool::entry::length_shift ) );

    return { .comparison = place, .display = place, .number = 0 };
  }

  auto World::name( std::string_view text ) -> unreal::Name {
    auto const known = names_.find( std::string { text } );

    if ( known != names_.end( ) ) {
      return {
        .comparison = known->second,
        .display    = known->second,
        .number     = 0,
      };
    }

    auto const made = entry( std::as_bytes( std::span { text } ), false );

    names_.emplace( text, made.display );

    return made;
  }

  auto World::name( std::u16string_view text ) -> unreal::Name {
    return entry( std::as_bytes( std::span { text } ), true );
  }

  auto World::add_object( Address type, unreal::Name name, Address outer,
                          std::size_t size ) -> Address {
    auto const object = allocate( std::max( size, unreal::object::size ) );

    put( object, unreal::object::index, count_ );
    put( object, unreal::object::type, type );
    put( object, unreal::object::name, name );
    put( object, unreal::object::outer, outer );
    add_item( object );

    return object;
  }

  auto World::add_item( Address object ) -> void {
    namespace item = unreal::object_array::item;

    if ( count_ == capacity ) {
      throw std::logic_error { "the world is full" };
    }

    put( items_ + ( static_cast< std::size_t >( count_ ) * item::size ),
         item::object, object );
    put( array_, unreal::object_array::count, ++count_ );
  }

  auto World::add_package( std::string_view name ) -> Address {
    // The class of the first package exists only after it.
    auto const type
      = core_.package == 0 ? 0 : get( core_.package, unreal::object::type );

    return add_object( type, this->name( name ), 0, 0x80 );
  }

  auto World::add_struct( Address type, std::string_view name, Address outer,
                          Address super, std::int32_t size ) -> Address {
    auto const made = add_object( type, this->name( name ), outer, type_size );

    put( made, unreal::structure::super, super );
    put( made, unreal::structure::properties_size, size );
    put( made, unreal::structure::alignment, 8 );

    return made;
  }

  auto World::make_property( std::string_view type, std::string_view name,
                             std::int32_t offset, std::int32_t size )
    -> Address {
    namespace layout = unreal::property;

    auto const made = allocate( layout::size + layout::tail::extent );

    put( made, layout::type, property_class( type ) );
    put( made, layout::name, this->name( name ) );
    put( made, layout::count, 1 );
    put( made, layout::element_size, size );
    put( made, layout::offset, offset );

    return made;
  }

  auto World::add_property( Address owner, std::string_view type,
                            std::string_view name, std::int32_t offset,
                            std::int32_t size ) -> Address {
    auto const made = make_property( type, name, offset, size );
    auto       last = get( owner, unreal::structure::properties );

    if ( last == 0 ) {
      put( owner, unreal::structure::properties, made );

      return made;
    }

    while ( auto const next = get( last, unreal::property::next ) ) {
      last = next;
    }

    put( last, unreal::property::next, made );

    return made;
  }

  auto World::add_enum( std::string_view name, Address outer,
                        std::span< Constant const > constants ) -> Address {
    namespace layout = unreal::enumeration;

    auto const made = add_object( core_.enumeration, this->name( name ), outer,
                                  layout::extent );
    auto const list = allocate( constants.size( ) * layout::constant::size );
    auto       slot = list;

    for ( auto const &[ text, value ] : constants ) {
      put( slot, layout::constant::name, this->name( text ) );
      put( slot, layout::constant::value, value );

      slot += layout::constant::size;
    }

    put( made, layout::constants, list );
    put( made, layout::count,
         static_cast< std::int32_t >( constants.size( ) ) );

    return made;
  }

  auto World::mark( Address object, std::uint32_t flags ) const -> void {
    namespace item = unreal::object_array::item;

    for ( std::int32_t index = 0; index < count_; ++index ) {
      auto const slot
        = items_ + ( static_cast< std::size_t >( index ) * item::size );

      if ( get( slot, item::object ) == object ) {
        put( slot, item::flags, flags );
      }
    }
  }

  auto World::allocate( std::size_t size ) -> Address {
    // A vector that never grows keeps its bytes where they are.
    return reinterpret_cast< Address >( memory_.emplace_back( size ).data( ) );
  }

  auto World::entry( std::span< std::byte const > text, bool wide )
    -> unreal::Name {
    namespace layout = unreal::name_pool;

    auto const length = wide ? text.size( ) / sizeof( char16_t ) : text.size( );
    auto const identifier = used_;
    auto const start      = block_ + ( layout::stride * identifier );
    auto const strides
      = ( layout::entry::text + text.size( ) + layout::stride - 1 )
      / layout::stride;

    if ( ( identifier + strides ) * layout::stride > block_size ) {
      throw std::logic_error { "the world has no room for another name" };
    }

    put( start, sdk::Field< std::uint32_t, 0 > {}, identifier );
    put(
      start, layout::entry::header,
      static_cast< std::uint16_t >( ( length << layout::entry::length_shift )
                                    | ( wide ? layout::entry::wide : 0U ) ) );
    std::ranges::copy(
      text, reinterpret_cast< std::byte * >( start + layout::entry::text ) );

    used_ += static_cast< std::uint32_t >( strides );

    return {
      .comparison = identifier,
      .display    = identifier,
      .number     = 0,
    };
  }

  auto World::property_class( std::string_view name ) -> Address {
    auto const known = property_classes_.find( std::string { name } );

    if ( known != property_classes_.end( ) ) {
      return known->second;
    }

    auto const made = allocate( 0x48 );

    put( made, unreal::property_class::name, this->name( name ) );
    property_classes_.emplace( name, made );

    return made;
  }
} // namespace dumper::fake
