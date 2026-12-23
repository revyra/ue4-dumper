#include "core/dump.hpp"
#include "core/session.hpp"
#include "fake/world.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <doctest/doctest.h>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {
  namespace unreal = dumper::sdk::unreal;
  namespace tail   = dumper::sdk::unreal::property::tail;

  using dumper::Difference;
  using dumper::Dump;
  using dumper::DumpError;
  using dumper::fake::put;
  using dumper::fake::World;
  using dumper::sdk::Address;

  // Where the program of a world has its code. Nothing reads it there.
  constexpr Address     code      = 0x1'0000'0000;
  constexpr std::size_t code_size = 0x1'0000;

  constexpr auto first_objects = World::first_objects;
  constexpr auto first_classes = World::first_classes;

  // A world, and the memory that its two globals are in.
  class Engine {
  public:
    [[nodiscard]] auto world( ) -> World & {
      return world_;
    }

    [[nodiscard]] auto core( ) const -> World::Core const & {
      return world_.core( );
    }

    [[nodiscard]] auto roots( std::uintptr_t slide = 0 ) const
      -> dumper::Engine {
      return {
        .objects   = reinterpret_cast< Address >( objects_.data( ) ),
        .names     = reinterpret_cast< Address >( names_.data( ) ),
        .slide     = slide,
        .code      = code - slide,
        .code_size = code_size,
      };
    }

    [[nodiscard]] auto dump( ) const -> Dump {
      auto read = dumper::dump( roots( ) );

      REQUIRE( read.has_value( ) );

      return std::move( read ).value( );
    }

  private:
    std::array< std::byte, unreal::object_array::extent > objects_ {};
    std::array< std::byte, World::names_size >            names_ {};
    World world_ { objects_, names_, code + 0x100 };
  };

  template < typename Type >
  auto find( std::vector< Type > const &items, std::string_view path )
    -> Type const & {
    auto const found = std::ranges::find( items, path, &Type::path );

    REQUIRE( found != items.end( ) );

    return *found;
  }

  template < typename Type >
  auto has( std::vector< Type > const &items, std::string_view path ) -> bool {
    return std::ranges::contains( items, path, &Type::path );
  }

  // A type as a dump describes it, with nothing in it.
  auto plain( std::string_view path, std::int32_t size ) -> dumper::Struct {
    return {
      .path       = std::string { path },
      .super      = {},
      .size       = size,
      .alignment  = 8,
      .properties = {},
    };
  }

  // A class of the first package that extends Object and adds nothing.
  auto add_class( Engine &engine, std::string_view name ) -> Address {
    auto const core = engine.core( );

    return engine.world( ).add_struct( core.type, name, core.package,
                                       core.object, 0x30 );
  }

  // The path of the type that a dump was refused over.
  auto type_of( dumper::Refusal const &refusal ) -> std::string_view {
    auto const *const mismatch
      = std::get_if< dumper::TypeMismatch >( &refusal.reason );

    REQUIRE( mismatch != nullptr );

    return mismatch->path;
  }

  // Where the class of a property keeps what the others do not have.
  auto behind( Address property ) -> Address {
    return property + unreal::property::size;
  }
} // namespace

TEST_CASE( "the first classes of an engine are dumped" ) {
  Engine const engine;
  auto const   dump = engine.dump( );

  CHECK( dump.classes.size( ) == first_classes );
  CHECK( dump.structs.size( ) == World::first_structs );
  CHECK( dump.functions.size( ) == World::first_functions );
  CHECK( dump.enums.size( ) == World::first_enums );
  CHECK( dump.objects == first_objects );
  CHECK( dump.unreadable == 0 );

  auto const &object = find( dump.classes, "/Script/CoreUObject.Object" );

  CHECK( object.super.empty( ) );
  CHECK( std::cmp_equal( object.size, unreal::object::size ) );
  CHECK( object.properties.empty( ) );
  CHECK( find( dump.classes, "/Script/CoreUObject.Class" ).super
         == "/Script/CoreUObject.Struct" );

  auto const &vector = find( dump.structs, "/Script/CoreUObject.Vector" );

  REQUIRE( vector.properties.size( ) == 3 );
  CHECK( vector.size == 12 );

  auto const &second = vector.properties.at( 1 );

  CHECK( second.name == "Y" );
  CHECK( second.type == "FloatProperty" );
  CHECK( second.offset == 4 );
  CHECK( second.size == 4 );
  CHECK( second.count == 1 );
  CHECK( second.target.empty( ) );
  CHECK( second.inner.empty( ) );
  CHECK_FALSE( second.bit.has_value( ) );
}

TEST_CASE( "a property names what its type refers to" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const core  = engine.core( );

  auto const package = world.add_package( "/Script/Game" );
  auto const hero
    = world.add_struct( core.type, "Hero", package, core.object, 0x80 );
  auto const mood = world.add_enum( "Mood", package, {} );

  put( behind( world.add_property( hero, "ObjectProperty", "Rival", 0x30, 8 ) ),
       tail::first, hero );

  auto const kind
    = world.add_property( hero, "ClassProperty", "Kind", 0x38, 8 );

  put( behind( kind ), tail::first, core.type );
  put( behind( kind ), tail::second, hero );
  put(
    behind( world.add_property( hero, "StructProperty", "Place", 0x40, 12 ) ),
    tail::first, core.vector );

  auto const tags
    = world.add_property( hero, "ArrayProperty", "Tags", 0x50, 16 );

  put( behind( tags ), tail::first,
       world.make_property( "NameProperty", "Tags", 0, 12 ) );

  auto const moods
    = world.add_property( hero, "MapProperty", "Moods", 0x60, 80 );
  auto const value = world.make_property( "EnumProperty", "Moods", 0, 1 );

  put( behind( moods ), tail::first,
       world.make_property( "IntProperty", "Moods_Key", 0, 4 ) );
  put( behind( moods ), tail::second, value );
  put( behind( value ), tail::first,
       world.make_property( "ByteProperty", "UnderlyingType", 0, 1 ) );
  put( behind( value ), tail::second, mood );

  auto const alive
    = world.add_property( hero, "BoolProperty", "Alive", 0x78, 1 );

  put( behind( alive ), tail::byte_offset, 0 );
  put( behind( alive ), tail::byte_mask, 0x04 );
  put( behind( alive ), tail::field_mask, 0x04 );

  // A flag of its own has the first bit of its byte, as the first flag of a
  // bit field has, and all bits of the byte are its.
  auto const seen = world.add_property( hero, "BoolProperty", "Seen", 0x79, 1 );

  put( behind( seen ), tail::byte_mask, 0x01 );
  put( behind( seen ), tail::field_mask, tail::whole_byte );

  auto const  dump = engine.dump( );
  auto const &read = find( dump.classes, "/Script/Game.Hero" );

  REQUIRE( read.properties.size( ) == 7 );
  CHECK_FALSE( read.properties.at( 6 ).bit.has_value( ) );
  CHECK( read.super == "/Script/CoreUObject.Object" );
  CHECK( read.properties.at( 0 ).target == "/Script/Game.Hero" );
  CHECK_FALSE( read.properties.at( 0 ).bit.has_value( ) );
  CHECK( read.properties.at( 1 ).target == "/Script/CoreUObject.Class" );
  CHECK( read.properties.at( 1 ).meta == "/Script/Game.Hero" );
  CHECK( read.properties.at( 2 ).target == "/Script/CoreUObject.Vector" );

  auto const &array = read.properties.at( 3 );

  REQUIRE( array.inner.size( ) == 1 );
  CHECK( array.inner.front( ).type == "NameProperty" );

  auto const &map = read.properties.at( 4 );

  REQUIRE( map.inner.size( ) == 2 );
  CHECK( map.inner.front( ).type == "IntProperty" );
  CHECK( map.inner.back( ).target == "/Script/Game.Mood" );
  REQUIRE( map.inner.back( ).inner.size( ) == 1 );
  CHECK( map.inner.back( ).inner.front( ).type == "ByteProperty" );

  CHECK( read.properties.at( 5 ).bit
         == dumper::Bit { .byte = 0, .mask = 0x04 } );
}

TEST_CASE( "a function is dumped with the address that its file has" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const core  = engine.core( );

  auto const jump
    = world.add_struct( core.function, "Jump", core.object, 0, 0 );

  world.add_property( jump, "FloatProperty", "Height", 0, 4 );
  world.add_struct( core.function, "Idle", core.object, 0, 0 );
  put( jump, unreal::function::flags, 0x0400 );
  put( jump, unreal::function::parameters_size, 4 );
  put( jump, unreal::function::native, 0x1'0000'5000 );

  auto const dump = dumper::dump( engine.roots( 0x4000 ) );

  REQUIRE( dump.has_value( ) );

  auto const &functions = dump.value( ).functions;
  auto const &read      = find( functions, "/Script/CoreUObject.Object.Jump" );

  CHECK( read.flags == 0x0400 );
  CHECK( read.native == 0x1'0000'1000 );
  CHECK( read.parameters_size == 4 );
  REQUIRE( read.parameters.size( ) == 1 );
  CHECK( read.parameters.front( ).name == "Height" );
  CHECK( find( functions, "/Script/CoreUObject.Object.Idle" ).native == 0 );
}

TEST_CASE( "an enumeration is dumped with its constants" ) {
  Engine engine;

  constexpr std::array constants {
    World::Constant {  "Mood::Calm",   0 },
    World::Constant { "Mood::Angry",  -5 },
    World::Constant {   "Mood::MAX", 255 },
  };

  engine.world( ).add_enum( "Mood", engine.core( ).package, constants );

  auto const  dump = engine.dump( );
  auto const &read = find( dump.enums, "/Script/CoreUObject.Mood" );

  REQUIRE( read.constants.size( ) == 3 );
  CHECK( read.constants.at( 1 ).name == "Mood::Angry" );
  CHECK( read.constants.at( 1 ).value == -5 );
  CHECK( read.constants.at( 2 ).value == 255 );
}

TEST_CASE( "the default object of a class of types is no type" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const core  = engine.core( );

  for ( auto const type : { core.type, core.function, core.enumeration } ) {
    put( world.add_object( type, world.name( "Default__Type" ), core.package,
                           World::type_size ),
         unreal::object::flags, unreal::object::class_default | 0x21U );
  }

  auto const dump = engine.dump( );

  CHECK( dump.objects == first_objects + 3 );
  CHECK( dump.unreadable == 0 );
  CHECK( dump.classes.size( ) == first_classes );
  CHECK( dump.functions.size( ) == World::first_functions );
  CHECK( dump.enums.size( ) == World::first_enums );
}

TEST_CASE( "an object that describes no type is counted and no more" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const hero  = add_class( engine, "Hero" );

  for ( int index = 0; index < 5; ++index ) {
    world.add_object( hero, world.name( "Hero" ), engine.core( ).package,
                      0x30 );
  }

  auto const dump = engine.dump( );

  CHECK( dump.objects == first_objects + 6 );
  CHECK( dump.unreadable == 0 );
  CHECK( dump.classes.size( ) == first_classes + 1 );
}

TEST_CASE( "an object of a class whose classes do not end is given up" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const ring  = add_class( engine, "Ring" );

  put( ring, unreal::structure::super, ring );
  world.add_object( ring, world.name( "Thing" ), engine.core( ).package, 0x30 );

  auto const dump = engine.dump( );

  // The class is a class all the same, and what it is of is not known.
  CHECK( dump.unreadable == 1 );
  CHECK( has( dump.classes, "/Script/CoreUObject.Ring" ) );
}

TEST_CASE( "a name has its number behind it, and may be UTF-16" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const core  = engine.core( );

  auto numbered = world.name( "Hero" );

  numbered.number = 3;

  world.add_object( core.type, numbered, core.package, World::type_size );
  world.add_object( core.type, world.name( u"\u0416\u0438\u0432" ),
                    core.package, World::type_size );

  auto const dump = engine.dump( );

  CHECK( has( dump.classes, "/Script/CoreUObject.Hero_2" ) );
  CHECK( has( dump.classes, "/Script/CoreUObject.\xD0\x96\xD0\xB8\xD0\xB2" ) );
}

TEST_CASE( "what cannot be read is counted and left out" ) {
  Engine     engine;
  auto      &world = engine.world( );
  auto const core  = engine.core( );

  auto const torn
    = world.add_struct( core.type, "Torn", core.package, core.object, 0x30 );
  auto const gone
    = world.add_struct( core.type, "Gone", core.package, core.object, 0x30 );

  // A pointer into the first page, which no process has mapped.
  put( torn, unreal::structure::properties, 0x10 );
  world.mark( gone, unreal::object_array::item::pending_kill );
  world.add_item( 0x10 );

  auto const dump = engine.dump( );

  // The class that is torn and the object that is not there are counted. The
  // one that the engine marked is no object any more.
  CHECK( dump.unreadable == 2 );
  CHECK( dump.objects == first_objects + 1 );
  CHECK_FALSE( has( dump.classes, "/Script/CoreUObject.Torn" ) );
  CHECK_FALSE( has( dump.classes, "/Script/CoreUObject.Gone" ) );
}

TEST_CASE( "an object that the collector has its mark on is left out" ) {
  Engine engine;

  engine.world( ).mark( add_class( engine, "Marked" ),
                        unreal::object_array::item::unreachable );

  auto const dump = engine.dump( );

  CHECK( dump.unreadable == 1 );
  CHECK( dump.objects == first_objects );
  CHECK_FALSE( has( dump.classes, "/Script/CoreUObject.Marked" ) );
}

TEST_CASE( "an object that is not in the slot that names it is left out" ) {
  Engine engine;

  put( add_class( engine, "Moved" ), unreal::object::index, 999 );

  auto const dump = engine.dump( );

  CHECK( dump.unreadable == 1 );
  CHECK( dump.objects == first_objects );
  CHECK_FALSE( has( dump.classes, "/Script/CoreUObject.Moved" ) );
}

TEST_CASE( "a name of a block that the pool does not have is no name" ) {
  Engine engine;

  // The table of blocks ends with the first one, and what lies behind it in
  // memory is not the pool.
  constexpr unreal::Name absent {
    .comparison = 5U << unreal::name_pool::shift,
    .display    = 5U << unreal::name_pool::shift,
    .number     = 0,
  };

  put( add_class( engine, "Named" ), unreal::object::name, absent );

  auto const dump = engine.dump( );

  CHECK( dump.unreadable == 1 );
  CHECK( dump.classes.size( ) == first_classes );
}

TEST_CASE( "a name that would end behind its block is no name" ) {
  Engine engine;

  // The entry starts two strides before the end of the block and says that its
  // text is a hundred long.
  put( add_class( engine, "Named" ), unreal::object::name,
       engine.world( ).plant( static_cast< std::uint16_t >(
                                ( 1U << unreal::name_pool::shift ) - 2U ),
                              100 ) );

  auto const dump = engine.dump( );

  CHECK( dump.unreadable == 1 );
  CHECK( dump.classes.size( ) == first_classes );
}

TEST_CASE( "a type that refers to nothing is dumped, and to noise is not" ) {
  Engine engine;
  auto  &world = engine.world( );

  // The first property refers to no class, which a program may have stripped.
  world.add_property( add_class( engine, "Bare" ), "ObjectProperty", "None",
                      0x30, 8 );

  // The second refers to an address in the first page, where no object is.
  put( behind( world.add_property( add_class( engine, "Lost" ),
                                   "ObjectProperty", "Gone", 0x30, 8 ) ),
       tail::first, 0x10 );

  auto const dump = engine.dump( );

  CHECK( dump.unreadable == 1 );
  CHECK( find( dump.classes, "/Script/CoreUObject.Bare" )
           .properties.front( )
           .target.empty( ) );
  CHECK_FALSE( has( dump.classes, "/Script/CoreUObject.Lost" ) );
}

TEST_CASE( "an object that is around itself is left out" ) {
  Engine     engine;
  auto const inside = add_class( engine, "Inside" );

  put( inside, unreal::object::outer, inside );

  CHECK( engine.dump( ).unreadable == 1 );
}

TEST_CASE( "a struct whose properties go in a ring is left out" ) {
  Engine     engine;
  auto const ring = engine.world( ).add_property( add_class( engine, "Ring" ),
                                                  "IntProperty", "A", 0, 4 );

  put( ring, unreal::property::next, ring );

  CHECK( engine.dump( ).unreadable == 1 );
}

TEST_CASE( "a property that is inside itself is left out" ) {
  Engine     engine;
  auto const list = engine.world( ).add_property( add_class( engine, "Nest" ),
                                                  "ArrayProperty", "A", 0, 16 );

  put( behind( list ), tail::first, list );

  CHECK( engine.dump( ).unreadable == 1 );
}

TEST_CASE( "a struct that extends itself is dumped as it is" ) {
  Engine     engine;
  auto const self = add_class( engine, "Self" );

  put( self, unreal::structure::super, self );

  auto const dump = engine.dump( );

  CHECK( dump.unreadable == 0 );
  CHECK( find( dump.classes, "/Script/CoreUObject.Self" ).super
         == "/Script/CoreUObject.Self" );
}

TEST_CASE( "an engine of another layout is refused" ) {
  Engine     engine;
  auto const core = engine.core( );

  SUBCASE( "no array of objects" ) {
    CHECK( dumper::dump( { .objects = 0x10, .names = 0, .slide = 0 } )
           == std::unexpected( DumpError::objects_unreadable ) );
  }

  SUBCASE( "no class that is its own class" ) {
    put( core.type, unreal::object::type, core.object );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( DumpError::class_of_classes_missing ) );
  }

  SUBCASE( "a first class under another name" ) {
    put( core.field, unreal::object::name, engine.world( ).name( "Other" ) );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( DumpError::core_class_missing ) );
  }

  SUBCASE( "a first class that extends another" ) {
    put( core.function, unreal::structure::super, core.field );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( DumpError::inheritance_differs ) );
  }

  SUBCASE( "an object of another size" ) {
    put( core.object, unreal::structure::properties_size, 0x28 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( DumpError::sizes_differ ) );
  }

  SUBCASE( "a struct of another size" ) {
    put( core.vector, unreal::structure::properties_size, 16 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::properties ) );
  }

  SUBCASE( "a property somewhere else" ) {
    auto const first
      = dumper::sdk::read( core.vector, unreal::structure::properties );
    auto const second
      = dumper::sdk::read( first.value_or( 0 ), unreal::property::next );

    REQUIRE( second.has_value( ) );
    put( second.value_or( 0 ), unreal::property::offset, 5 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::properties ) );
  }
}

TEST_CASE( "an engine that keeps a member somewhere else is refused" ) {
  namespace function = unreal::function;
  namespace property = unreal::property;

  Engine const engine;
  auto const   core = engine.core( );

  SUBCASE( "the flags of an object" ) {
    put( core.default_object, unreal::object::flags, 0x21 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( DumpError::defaults_differ ) );
  }

  SUBCASE( "the alignment of a struct" ) {
    put( core.vector, unreal::structure::alignment, 8 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::properties ) );
  }

  SUBCASE( "the flags of a property" ) {
    put( core.entry_point, property::flags, property::flag::number );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::function ) );
  }

  SUBCASE( "the flags of a function" ) {
    put( core.event, function::flags, function::flag::native );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::function ) );
  }

  SUBCASE( "the size of the parameters of a function" ) {
    put( core.event, function::parameters_size, 8 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::function ) );
  }

  SUBCASE( "the code of a function" ) {
    put( core.event, function::native, code + code_size );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::function ) );
  }

  SUBCASE( "the value of a constant" ) {
    namespace layout = unreal::enumeration;

    auto const constants = dumper::sdk::read( core.axis, layout::constants );

    REQUIRE( constants.has_value( ) );
    put( constants.value_or( 0 ) + layout::constant::size,
         layout::constant::value, 7 );

    CHECK( dumper::dump( engine.roots( ) )
           == std::unexpected( Difference::constants ) );
  }
}

TEST_CASE( "an engine that keeps the bits of a flag elsewhere is refused" ) {
  Engine const engine;
  auto const   core = engine.core( );

  SUBCASE( "a flag of its own reads as one of a bit field" ) {
    put( behind( core.whole_flag ), tail::field_mask, 0x01 );
  }

  SUBCASE( "a flag of a bit field reads as one of its own" ) {
    put( behind( core.bit_flag ), tail::field_mask, tail::whole_byte );
  }

  SUBCASE( "two flags of a bit field read as one bit" ) {
    put( behind( core.bit_flag ), tail::byte_mask, 0x04 );
  }

  SUBCASE( "a flag of a bit field reads as one of another byte" ) {
    put( behind( core.bit_flag ), tail::byte_offset, 1 );
  }

  SUBCASE( "a flag of a bit field reads as two bits" ) {
    put( behind( core.bit_flag ), tail::byte_mask, 0x18 );
  }

  CHECK( dumper::dump( engine.roots( ) )
         == std::unexpected( Difference::bits ) );
}

TEST_CASE( "a refusal names the type that the engine reads otherwise" ) {
  Engine engine;

  SUBCASE( "a type that differs" ) {
    put( engine.core( ).vector, unreal::structure::alignment, 8 );

    auto const read = dumper::dump( engine.roots( ) );

    REQUIRE_FALSE( read.has_value( ) );
    CHECK( type_of( read.error( ) ) == "/Script/CoreUObject.Vector" );
    CHECK( dumper::describe( read.error( ) )
           == "/Script/CoreUObject.Vector is not there with the size and the "
              "properties that every game has" );
  }

  SUBCASE( "a type that is not there" ) {
    put( engine.core( ).actor, unreal::object::name,
         engine.world( ).name( "Pawn" ) );

    auto const read = dumper::dump( engine.roots( ) );

    REQUIRE_FALSE( read.has_value( ) );
    CHECK( read.error( ) == Difference::properties );
    CHECK( type_of( read.error( ) ) == "/Script/Engine.Actor" );
  }

  SUBCASE( "a function" ) {
    put( engine.core( ).event, unreal::function::parameters_size, 8 );

    auto const read = dumper::dump( engine.roots( ) );

    REQUIRE_FALSE( read.has_value( ) );
    CHECK( type_of( read.error( ) )
           == "/Script/CoreUObject.Object.ExecuteUbergraph" );
  }

  SUBCASE( "an enumeration" ) {
    put( engine.core( ).axis, unreal::enumeration::count, 2 );

    auto const read = dumper::dump( engine.roots( ) );

    REQUIRE_FALSE( read.has_value( ) );
    CHECK( read.error( ) == Difference::constants );
    CHECK( type_of( read.error( ) ) == "/Script/CoreUObject.EAxis" );
  }
}

TEST_CASE( "an engine that keeps what a type refers to elsewhere is refused" ) {
  Engine     engine;
  auto const core = engine.core( );

  SUBCASE( "the class of an object" ) {
    put( behind( core.owner ), tail::first, 0 );
  }

  SUBCASE( "the enumeration of an enumeration property" ) {
    put( behind( core.method ), tail::second, 0 );
  }

  SUBCASE( "the element of a container" ) {
    put( behind( core.list ), tail::first,
         engine.world( ).make_property( "IntProperty", "PackageNames", 0, 4 ) );
  }

  CHECK( dumper::dump( engine.roots( ) )
         == std::unexpected( Difference::targets ) );
}

TEST_CASE( "an engine that was never read is given up after a few tries" ) {
  using dumper::Failure;

  dumper::Session session;

  CHECK( session.failed( ) == Failure::first );
  CHECK( session.failed( ) == Failure::another );
  CHECK( session.failed( ) == Failure::last );
  CHECK_FALSE( session.has_read( ) );
}

TEST_CASE( "an engine that was read once is never given up" ) {
  using dumper::Failure;

  dumper::Session session;

  // Two failures are not enough to give it up before.
  CHECK( session.failed( ) == Failure::first );
  CHECK( session.failed( ) == Failure::another );

  session.succeeded( );

  CHECK( session.has_read( ) );
  CHECK( session.failed( ) == Failure::first );
  CHECK( session.failed( ) == Failure::another );
  CHECK( session.failed( ) == Failure::another );
  CHECK( session.failed( ) == Failure::another );

  // A dump that is read makes the next failure the first again.
  session.succeeded( );

  CHECK( session.failed( ) == Failure::first );
}

TEST_CASE( "an archive counts the types that are new or have changed" ) {
  Dump first;
  Dump second;

  first.classes = { plain( "/A.One", 8 ), plain( "/A.Two", 16 ) };

  // The second dump lost a class, found one, and reads another differently.
  second.classes = { plain( "/A.Three", 24 ), plain( "/A.One", 32 ) };
  second.enums.push_back( { .path = "/A.Mood", .constants = {} } );

  dumper::Archive archive;

  CHECK( archive.add( first ).added == 2 );
  CHECK( archive.add( first ).added == 0 );

  auto const change = archive.add( second );

  CHECK( change.added == 2 );
  CHECK( change.replaced == std::vector< std::string > { "/A.One" } );

  auto const again = archive.add( second );

  CHECK( again.added == 0 );
  CHECK( again.replaced.empty( ) );
}

TEST_CASE( "an archive keeps what its dumps had between them" ) {
  Dump first;
  Dump second;

  first.objects    = 20;
  first.unreadable = 3;
  first.classes    = { plain( "/A.One", 8 ), plain( "/A.Two", 16 ) };

  second.objects = 5;
  second.classes = { plain( "/A.Three", 24 ), plain( "/A.One", 32 ) };

  dumper::Archive archive;

  archive.add( first );
  archive.add( second );

  // Each type is where it first came, and as it was read last.
  std::vector const expected {
    plain( "/A.One", 32 ),
    plain( "/A.Two", 16 ),
    plain( "/A.Three", 24 ),
  };

  CHECK( archive.types( ).classes == expected );
  CHECK( archive.types( ).objects == 5 );
  CHECK( archive.types( ).unreadable == 0 );

  // A dump that changes no type leaves the numbers with the types that they
  // were counted with.
  second.objects    = 9;
  second.unreadable = 4;

  CHECK( dumper::is_empty( archive.add( second ) ) );
  CHECK( archive.types( ).objects == 5 );
  CHECK( archive.types( ).unreadable == 0 );
}

TEST_CASE( "of the types of a dump that share a path the first one counts" ) {
  Dump dump;

  dump.classes = { plain( "/A.One", 8 ), plain( "/A.One", 16 ) };

  dumper::Archive archive;

  auto const first = archive.add( dump );

  CHECK( first.added == 1 );
  CHECK( first.repeated == 1 );

  // The two do not replace each other with every dump.
  auto const second = archive.add( dump );

  CHECK( dumper::is_empty( second ) );
  CHECK( second.repeated == 1 );
  CHECK( archive.types( ).classes == std::vector { plain( "/A.One", 8 ) } );
}

TEST_CASE( "a dump is one JSON document" ) {
  Dump dump;

  dump.objects = 3;
  dump.classes.push_back( {
    .path       = "/Script/Game.Hero",
    .super      = {},
    .size       = 64,
    .alignment  = 8,
    .properties = { {
      .name   = "Alive",
      .type   = "BoolProperty",
      .offset = 48,
      .size   = 1,
      .count  = 1,
      .flags  = 0x1'0000'0005,
      .target = {},
      .meta   = {},
      .bit    = dumper::Bit { .byte = 0, .mask = 4 },
      .inner  = {},
    }, },
  } );
  dump.functions.push_back( {
    .path            = "/Script/Game.Hero.Jump",
    .flags           = 0x400,
    .native          = 0x1'0000'1000,
    .parameters_size = 0,
    .parameters      = {},
  } );
  dump.enums.push_back( {
    .path      = "/Script/Game.Mood",
    .constants = { { .name = "Calm", .value = -1 } },
  } );

  CHECK(
    dumper::to_json( dump, { .name = "Game", .uuid = {} } )
    == R"({"image":{"name":"Game","uuid":null},"objects":3,"unreadable":0,)"
       R"("classes":[{"path":"/Script/Game.Hero","super":null,"size":64,)"
       R"("alignment":8,"properties":[{"name":"Alive","type":"BoolProperty",)"
       R"("offset":48,"size":1,"count":1,"flags":"0x100000005",)"
       R"("bit":{"byte":0,"mask":4}}]}],"structs":[],)"
       R"("functions":[{"path":"/Script/Game.Hero.Jump","flags":"0x400",)"
       R"("native":"0x100001000","parameters_size":0,"parameters":[]}],)"
       R"("enums":[{"path":"/Script/Game.Mood",)"
       R"("constants":[{"name":"Calm","value":-1}]}]})"
       "\n" );
}
