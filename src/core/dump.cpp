#include "core/dump.hpp"

#include "core/names.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dumper {
  namespace {
    namespace unreal = sdk::unreal;

    using sdk::Address;

    // No chain of the engine is this deep: of the objects around an object, or
    // of the structs under a struct. One that goes on was torn while it was
    // read.
    constexpr std::size_t deepest = 64;

    // A type of the engine nests two properties deep: a map of enumerations.
    // The limit is on the depth, and with it on the number, because a map has
    // two inner properties.
    constexpr std::size_t innermost = 6;

    // No struct has this many properties, and no enumeration this many
    // constants.
    constexpr std::size_t longest = 0x1'0000;

    // What every object starts with.
    struct Object {
      Address      address = 0;
      Address      type    = 0;
      unreal::Name name {};
      Address      outer = 0;

      // The number of the slot of the array that the object says it is in.
      std::int32_t index = 0;

      // Whether it holds the default values of its class. Such an object is of
      // the class that it stands for, so the default object of the class of
      // functions looks like a function and is none.
      bool is_default = false;

      friend auto operator== ( Object const &, Object const & ) -> bool
        = default;
    };

    auto read_object( Address address ) -> std::optional< Object > {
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

    // The objects that the array had when it was read, and how many more it
    // names that could not be read.
    struct Snapshot {
      std::vector< Object > objects;
      std::size_t           unreadable = 0;
    };

    // The object that a slot of the array names. There is none when the
    // collector has its mark on the object, because it may be about to destroy
    // it; when the object is not there; and when it says that it is in another
    // slot, because then it is not the object that this slot named.
    auto read_slot( std::size_t slot, Address object, std::uint32_t flags )
      -> std::optional< Object > {
      namespace item = unreal::object_array::item;

      if ( ( flags & item::unreachable ) != 0 ) {
        return std::nullopt;
      }

      auto const read = read_object( object );

      if ( !read || !std::cmp_equal( read->index, slot ) ) {
        return std::nullopt;
      }

      return read;
    }

    // Adds the objects that the items of one chunk point to. `first` is the
    // number of the slot that the chunk starts with.
    auto read_chunk( Address chunk, std::size_t first, std::size_t length,
                     Snapshot &snapshot ) -> void {
      namespace item = unreal::object_array::item;

      std::vector< std::byte > items( length * item::size );

      if ( chunk == 0 || !sdk::read_memory( chunk, items ) ) {
        snapshot.unreadable += length;

        return;
      }

      for ( auto const [ slot, bytes ] :
            std::views::zip( std::views::iota( first ),
                             utils::records( items, item::size ) ) ) {
        auto const object = sdk::load( bytes, item::object ).value_or( 0 );
        auto const flags  = sdk::load( bytes, item::flags ).value_or( 0 );

        // A slot is empty after its object is gone, and the engine marks an
        // object before it destroys it.
        if ( object == 0 || ( flags & item::pending_kill ) != 0 ) {
          continue;
        }

        if ( auto const read = read_slot( slot, object, flags ) ) {
          snapshot.objects.push_back( *read );
        } else {
          ++snapshot.unreadable;
        }
      }
    }

    auto read_objects( Address array ) -> std::optional< Snapshot > {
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

      Snapshot   snapshot;
      auto const total = static_cast< std::size_t >( count );
      auto       left  = total;

      snapshot.objects.reserve( total );

      for ( Address place = table; left > 0; place += sizeof( Address ) ) {
        auto const length = std::min( left, layout::chunk_length );
        auto const chunk  = sdk::read( place, sdk::Field< Address, 0 > {} );

        read_chunk( chunk.value_or( 0 ), total - left, length, snapshot );

        left -= length;
      }

      return snapshot;
    }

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

    // The struct of three numbers that every engine has, and that the layout of
    // a property is checked against.
    auto is_vector( Struct const &read ) -> bool {
      using Member = std::tuple< std::string_view, std::int32_t >;

      static constexpr std::array members {
        Member { "X", 0 },
        Member { "Y", 4 },
        Member { "Z", 8 },
      };

      return read.size == 12
          && std::ranges::equal(
               read.properties, members,
               []( Property const &property, Member const &member ) -> bool {
                 return property.type == "FloatProperty" && property.size == 4
                     && Member { property.name, property.offset } == member;
               } );
    }

    // The classes that the others are told by.
    struct Core {
      Address object        = 0;
      Address field         = 0;
      Address structure     = 0;
      Address type          = 0;
      Address script_struct = 0;
      Address function      = 0;
      Address enumeration   = 0;
    };

    enum class Kind : std::uint8_t {
      other,
      type,
      structure,
      function,
      enumeration,
    };

    class Reader {
    public:
      Reader( Engine const &engine, Snapshot snapshot ) :
        engine_ { engine },
        names_ { engine.names },
        objects_ { std::move( snapshot.objects ) },
        unreadable_ { snapshot.unreadable } {
        for ( auto const &object : objects_ ) {
          headers_.emplace( object.address, object );
        }
      }

      [[nodiscard]] auto run( ) -> std::expected< Dump, DumpError > {
        return find_core( )
          .and_then(
            [ this ]( Core const &core ) -> std::expected< void, DumpError > {
              core_ = core;

              return verify( );
            } )
          .transform( [ this ] -> Dump {
            return collect( );
          } );
      }

    private:
      // A property, and the one that follows it in its struct.
      struct Link {
        Property property;
        Address  next = 0;
      };

      [[nodiscard]] auto header( Address address ) const
        -> std::optional< Object > {
        auto const known = headers_.find( address );

        return known == headers_.end( ) ? read_object( address )
                                        : std::optional { known->second };
      }

      // Empty for no object, and for one whose names cannot be read.
      auto path( Address address ) -> std::string {
        std::vector< std::pair< Address, std::string > > chain;
        std::string                                      result;

        // Outwards, up to the first object whose path is known already.
        for ( Address current = address; current != 0; ) {
          if ( auto const known = paths_.find( current );
               known != paths_.end( ) ) {
            result = known->second;

            break;
          }

          auto const object = header( current );
          auto       text = object ? names_.text( object->name ) : std::nullopt;

          if ( !text || chain.size( ) == deepest ) {
            return {};
          }

          chain.emplace_back( current, std::move( *text ) );

          current = object->outer;
        }

        for ( auto const &[ object, name ] : chain | std::views::reverse ) {
          result
            = result.empty( ) ? name : std::format( "{}.{}", result, name );

          paths_.emplace( object, result );
        }

        return result;
      }

      // The object of a class that has the path. Zero when there is none.
      auto find( Address type, std::string_view wanted ) -> Address {
        auto const found = std::ranges::find_if(
          objects_, [ & ]( Object const &object ) -> bool {
            return object.type == type && path( object.address ) == wanted;
          } );

        return found == objects_.end( ) ? 0 : found->address;
      }

      auto find_core( ) -> std::expected< Core, DumpError > {
        // The class of all classes is the one object that is its own class.
        auto const self
          = std::ranges::find_if( objects_, []( Object const &object ) -> bool {
              return object.type == object.address;
            } );

        if ( self == objects_.end( )
             || path( self->address ) != "/Script/CoreUObject.Class" ) {
          return std::unexpected( DumpError::class_of_classes_missing );
        }

        Core const core {
          .object    = find( self->address, "/Script/CoreUObject.Object" ),
          .field     = find( self->address, "/Script/CoreUObject.Field" ),
          .structure = find( self->address, "/Script/CoreUObject.Struct" ),
          .type      = self->address,
          .script_struct
          = find( self->address, "/Script/CoreUObject.ScriptStruct" ),
          .function    = find( self->address, "/Script/CoreUObject.Function" ),
          .enumeration = find( self->address, "/Script/CoreUObject.Enum" ),
        };

        if ( std::ranges::contains(
               std::array {
                 core.object,
                 core.field,
                 core.structure,
                 core.script_struct,
                 core.function,
                 core.enumeration,
               },
               Address { 0 } ) ) {
          return std::unexpected( DumpError::core_class_missing );
        }

        return core;
      }

      // Compares the layout that the project knows with what the first classes
      // of the engine say about themselves.
      auto verify( ) -> std::expected< void, DumpError > {
        using Step = std::pair< Address, Address >;

        for ( auto const &[ derived, base ] : {
                Step {          core_.type, core_.structure },
                Step {     core_.structure,     core_.field },
                Step {         core_.field,    core_.object },
                Step {        core_.object,               0 },
                Step { core_.script_struct, core_.structure },
                Step {      core_.function, core_.structure },
                Step {   core_.enumeration,     core_.field },
        } ) {
          if ( sdk::read( derived, unreal::structure::super ) != base ) {
            return std::unexpected( DumpError::inheritance_differs );
          }
        }

        using Size = std::pair< Address, std::size_t >;

        for ( auto const &[ type, size ] : {
                Size {    core_.object,    unreal::object::size },
                Size {     core_.field,     unreal::field::size },
                Size { core_.structure, unreal::structure::size },
                Size {  core_.function,  unreal::function::size },
        } ) {
          auto const stated
            = sdk::read( type, unreal::structure::properties_size );

          if ( !stated || !std::cmp_equal( *stated, size ) ) {
            return std::unexpected( DumpError::sizes_differ );
          }
        }

        auto const vector
          = header( find( core_.script_struct, "/Script/CoreUObject.Vector" ) );
        auto const read = vector ? structure( *vector ) : std::nullopt;

        if ( !read || !is_vector( *read ) ) {
          return std::unexpected( DumpError::properties_differ );
        }

        return {};
      }

      auto collect( ) -> Dump {
        Dump dump;

        dump.objects    = objects_.size( );
        dump.unreadable = unreadable_;

        for ( auto const &object : objects_ ) {
          collect( dump, object );
        }

        return dump;
      }

      auto collect( Dump &dump, Object const &object ) -> void {
        if ( object.is_default ) {
          return;
        }

        auto const told = kind( object.type );

        if ( !told ) {
          ++dump.unreadable;

          return;
        }

        switch ( *told ) {
          case Kind::type :
            keep( dump.classes, structure( object ), dump );

            break;
          case Kind::structure :
            keep( dump.structs, structure( object ), dump );

            break;
          case Kind::function :
            keep( dump.functions, function( object ), dump );

            break;
          case Kind::enumeration :
            keep( dump.enums, enumeration( object ), dump );

            break;
          case Kind::other :
            break;
        }
      }

      template < typename Type >
      static auto keep( std::vector< Type > &into, std::optional< Type > read,
                        Dump &dump ) -> void {
        if ( read ) {
          into.push_back( std::move( *read ) );
        } else {
          ++dump.unreadable;
        }
      }

      // What the objects of a class are: a class is told by the classes that it
      // extends. There is no answer when they cannot be read, and the next
      // object of the class asks again.
      auto kind( Address type ) -> std::optional< Kind > {
        if ( auto const known = kinds_.find( type ); known != kinds_.end( ) ) {
          return known->second;
        }

        auto    found   = Kind::other;
        Address current = type;

        for ( std::size_t depth = 0; current != 0 && depth < deepest;
              ++depth ) {
          found = exact_kind( current );

          if ( found != Kind::other ) {
            break;
          }

          auto const super = sdk::read( current, unreal::structure::super );

          if ( !super ) {
            return std::nullopt;
          }

          current = *super;
        }

        kinds_.emplace( type, found );

        return found;
      }

      // Whether the object is still the one that the array had. The engine
      // destroys objects while they are read and puts others in their place,
      // so what was read of an object counts only when this holds afterwards.
      static auto is_unchanged( Object const &object ) -> bool {
        return read_object( object.address ) == object;
      }

      [[nodiscard]] auto exact_kind( Address type ) const -> Kind {
        if ( type == core_.type ) {
          return Kind::type;
        }

        if ( type == core_.script_struct ) {
          return Kind::structure;
        }

        if ( type == core_.function ) {
          return Kind::function;
        }

        return type == core_.enumeration ? Kind::enumeration : Kind::other;
      }

      auto structure( Object const &object ) -> std::optional< Struct > {
        namespace layout = unreal::structure;

        auto const block = sdk::Block< layout::size >::at( object.address );

        if ( !block ) {
          return std::nullopt;
        }

        auto        own   = path( object.address );
        auto        owned = properties( block->get( layout::properties ) );
        std::string super;

        if ( own.empty( ) || !owned
             || !refer( super, block->get( layout::super ) )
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

      auto function( Object const &object ) -> std::optional< Function > {
        namespace layout = unreal::function;

        auto const block = sdk::Block< layout::size >::at( object.address );

        if ( !block ) {
          return std::nullopt;
        }

        auto own   = path( object.address );
        auto owned = properties( block->get( unreal::structure::properties ) );

        if ( own.empty( ) || !owned || !is_unchanged( object ) ) {
          return std::nullopt;
        }

        auto const native = block->get( layout::native );

        return Function {
          .path            = std::move( own ),
          .flags           = block->get( layout::flags ),
          .native          = native == 0 ? 0 : native - engine_.slide,
          .parameters_size = block->get( layout::parameters_size ),
          .parameters      = std::move( *owned ),
        };
      }

      auto enumeration( Object const &object ) -> std::optional< Enum > {
        namespace layout = unreal::enumeration;

        auto const block = sdk::Block< layout::extent >::at( object.address );
        auto       own   = path( object.address );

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
          auto       text  = name ? names_.text( *name ) : std::nullopt;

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

      // The properties of a struct, from the first one on.
      auto properties( Address first )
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

      auto property( Address address, std::size_t depth )
        -> std::optional< Link > {
        namespace layout = unreal::property;

        auto const block = sdk::Block< layout::size >::at( address );

        if ( !block ) {
          return std::nullopt;
        }

        auto name = names_.text( block->get( layout::name ) );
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

      // Names the object that a type refers to. A type may refer to none, and
      // then the name stays empty. False when it refers to an object that
      // cannot be named: an empty name must not stand for both.
      auto refer( std::string &name, Address object ) -> bool {
        name = path( object );

        return object == 0 || !name.empty( );
      }

      // Adds what the class of a property keeps behind the shared members.
      auto extend( Property &property, Address tail, std::size_t depth )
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

      auto nest( Property &outer, Address inner, std::size_t depth ) -> bool {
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

      // The name of a class of properties, such as IntProperty.
      auto property_class( Address address ) -> std::optional< std::string > {
        if ( auto const known = property_classes_.find( address );
             known != property_classes_.end( ) ) {
          return known->second;
        }

        auto const name = sdk::read( address, unreal::property_class::name );
        auto       text = name ? names_.text( *name ) : std::nullopt;

        if ( text ) {
          property_classes_.emplace( address, *text );
        }

        return text;
      }

      Engine                                     engine_;
      Names                                      names_;
      std::vector< Object >                      objects_;
      std::size_t                                unreadable_;
      Core                                       core_;
      std::unordered_map< Address, Object >      headers_;
      std::unordered_map< Address, std::string > paths_;
      std::unordered_map< Address, Kind >        kinds_;
      std::unordered_map< Address, std::string > property_classes_;
    };
  } // namespace

  auto dump( Engine const &engine ) -> std::expected< Dump, DumpError > {
    auto snapshot = read_objects( engine.objects );

    if ( !snapshot ) {
      return std::unexpected( DumpError::objects_unreadable );
    }

    return Reader { engine, std::move( *snapshot ) }.run( );
  }

  auto describe( DumpError error ) -> std::string_view {
    switch ( error ) {
      using enum DumpError;

      case objects_unreadable :
        return "the array of objects cannot be read, or it is empty";
      case class_of_classes_missing :
        return "no object is its own class and is named Class";
      case core_class_missing :
        return "a class that every engine has is missing";
      case inheritance_differs :
        return "the first classes do not extend each other as they must";
      case sizes_differ :
        return "the first classes state other sizes than the layout has";
      case properties_differ :
        return "the properties of Vector are not three numbers";
    }

    std::unreachable( );
  }
} // namespace dumper
