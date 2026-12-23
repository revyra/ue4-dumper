#include "core/dump.hpp"

#include "core/known.hpp"
#include "core/names.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"
#include "utils/bytes.hpp"

#include <algorithm>
#include <array>
#include <concepts>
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

    // How many objects the array named and gave, and how many it named and did
    // not give.
    struct Counts {
      std::size_t read       = 0;
      std::size_t unreadable = 0;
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

    // Shows the objects that the items of one chunk point to. `first` is the
    // number of the slot that the chunk starts with, and `items` is the room
    // for its items.
    template < std::invocable< Object const & > Visit >
    auto read_chunk( Address chunk, std::size_t first,
                     std::span< std::byte > items, Counts &counts,
                     Visit &visit ) -> void {
      namespace item = unreal::object_array::item;

      if ( chunk == 0 || !sdk::read_memory( chunk, items ) ) {
        counts.unreadable += items.size( ) / item::size;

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
          ++counts.read;

          visit( *read );
        } else {
          ++counts.unreadable;
        }
      }
    }

    // Shows each object of the array to `visit` as it is read, and keeps
    // none: a program has millions of objects, and a few in a hundred of them
    // describe a type. There is no answer when the array cannot be read.
    template < std::invocable< Object const & > Visit >
    auto read_objects( Address array, Visit visit ) -> std::optional< Counts > {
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

      Counts     counts;
      auto const total = static_cast< std::size_t >( count );
      auto       left  = total;

      // The items of one chunk at a time, each chunk in the same bytes.
      std::vector< std::byte > items( std::min( total, layout::chunk_length )
                                      * layout::item::size );

      for ( Address place = table; left > 0; place += sizeof( Address ) ) {
        auto const length = std::min( left, layout::chunk_length );
        auto const chunk  = sdk::read( place, sdk::Field< Address, 0 > {} );

        read_chunk( chunk.value_or( 0 ), total - left,
                    std::span { items }.first( length * layout::item::size ),
                    counts, visit );

        left -= length;
      }

      return counts;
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

    // What a class is by its own path, among the classes that the others are
    // told by.
    auto kind_of( std::string_view path ) -> Kind {
      using Entry = std::pair< std::string_view, Kind >;

      static constexpr std::array table {
        Entry {          known::path::type,        Kind::type },
        Entry { known::path::script_struct,   Kind::structure },
        Entry {      known::path::function,    Kind::function },
        Entry {   known::path::enumeration, Kind::enumeration },
      };

      for ( auto const &[ known, kind ] : table ) {
        if ( known == path ) {
          return kind;
        }
      }

      return Kind::other;
    }

    class Reader {
    public:
      explicit Reader( Engine const &engine ) :
        engine_ { engine },
        names_ { engine.names } { }

      [[nodiscard]] auto run( ) -> std::expected< Dump, DumpError > {
        auto const counts = read_objects(
          engine_.objects, [ this ]( Object const &object ) -> void {
            sort( object );
          } );

        if ( !counts ) {
          return std::unexpected( DumpError::objects_unreadable );
        }

        counts_ = *counts;

        // A class was named when its first object came, which may be before
        // the class itself came and was kept. The engine may have put another
        // object there in between, so what a dump writes is named anew, by
        // what was kept.
        paths_.clear( );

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

      // Keeps an object that describes a type, and lets every other one go.
      auto sort( Object const &object ) -> void {
        if ( object.is_default ) {
          if ( !default_ && is_default_of_object( object ) ) {
            default_ = object;
          }

          return;
        }

        auto const told = kind( object.type );

        if ( !told ) {
          ++untold_;
        } else if ( *told != Kind::other ) {
          types_.push_back( object );
          headers_.emplace( object.address, object );
        } else {
          // An object of the program, which a dump has no word about.
        }
      }

      // Whether the object holds the default values of Object. The name
      // first: a program has thousands of default objects, and asking for the
      // path of each would keep them all.
      auto is_default_of_object( Object const &object ) -> bool {
        auto const name = names_.text( object.name );

        return name && known::path::default_object.ends_with( *name )
            && path( object.address ) == known::path::default_object;
      }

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

      // The type of a class that has the path. Zero when there is none.
      auto find( Address type, std::string_view wanted ) -> Address {
        auto const found = std::ranges::find_if(
          types_, [ & ]( Object const &object ) -> bool {
            return object.type == type && path( object.address ) == wanted;
          } );

        return found == types_.end( ) ? 0 : found->address;
      }

      auto find_core( ) -> std::expected< Core, DumpError > {
        // The class of all classes is the one object that is its own class.
        auto const self
          = std::ranges::find_if( types_, []( Object const &object ) -> bool {
              return object.type == object.address;
            } );

        if ( self == types_.end( )
             || path( self->address ) != known::path::type ) {
          return std::unexpected( DumpError::class_of_classes_missing );
        }

        Core const core {
          .object        = find( self->address, known::path::object ),
          .field         = find( self->address, known::path::field ),
          .structure     = find( self->address, known::path::structure ),
          .type          = self->address,
          .script_struct = find( self->address, known::path::script_struct ),
          .function      = find( self->address, known::path::function ),
          .enumeration   = find( self->address, known::path::enumeration ),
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

      // Compares the layout that the project knows with what the engine says
      // about types that every game has. Each member that a dump writes out
      // of a type is behind one of the answers, so a layout that differs in
      // one is refused and does not fill a dump with noise.
      auto verify( ) -> std::expected< void, DumpError > {
        using enum DumpError;

        if ( !extends( ) ) {
          return std::unexpected( inheritance_differs );
        }

        if ( !states_sizes( ) ) {
          return std::unexpected( sizes_differ );
        }

        // The classes were found among the objects without the flag of a
        // default object, so the flag is on the one and on none of the others.
        if ( !default_ || default_->type != core_.object ) {
          return std::unexpected( defaults_differ );
        }

        if ( !holds( core_.script_struct, known::path::vector,
                     &Reader::structure, known::is_vector ) ) {
          return std::unexpected( properties_differ );
        }

        if ( !holds( core_.function, known::path::event, &Reader::function,
                     [ this ]( Function const &read ) -> bool {
                       return known::is_event( read ) && is_code( read.native );
                     } ) ) {
          return std::unexpected( functions_differ );
        }

        if ( !holds( core_.enumeration, known::path::axis, &Reader::enumeration,
                     known::is_axis ) ) {
          return std::unexpected( enumerations_differ );
        }

        if ( !holds( core_.script_struct, known::path::filter,
                     &Reader::structure, known::has_whole_flags )
             || !holds( core_.type, known::path::actor, &Reader::structure,
                        known::has_bit_fields ) ) {
          return std::unexpected( bits_differ );
        }

        if ( !holds( core_.script_struct, known::path::filter,
                     &Reader::structure, known::lists_names )
             || !holds( core_.type, known::path::actor, &Reader::structure,
                        known::names_targets ) ) {
          return std::unexpected( targets_differ );
        }

        return {};
      }

      // Whether the first classes extend each other as those of every engine
      // do.
      [[nodiscard]] auto extends( ) const -> bool {
        using Step = std::pair< Address, Address >;

        return std::ranges::all_of(
          std::array {
            Step {          core_.type, core_.structure },
            Step {     core_.structure,     core_.field },
            Step {         core_.field,    core_.object },
            Step {        core_.object,               0 },
            Step { core_.script_struct, core_.structure },
            Step {      core_.function, core_.structure },
            Step {   core_.enumeration,     core_.field },
        },
          []( Step const &step ) -> bool {
            return sdk::read( step.first, unreal::structure::super )
                == step.second;
          } );
      }

      // Whether the first classes state the sizes that the layout has.
      [[nodiscard]] auto states_sizes( ) const -> bool {
        using Size = std::pair< Address, std::size_t >;

        return std::ranges::all_of(
          std::array {
            Size {    core_.object,    unreal::object::size },
            Size {     core_.field,     unreal::field::size },
            Size { core_.structure, unreal::structure::size },
            Size {  core_.function,  unreal::function::size },
        },
          []( Size const &size ) -> bool {
            auto const stated
              = sdk::read( size.first, unreal::structure::properties_size );

            return stated && std::cmp_equal( *stated, size.second );
          } );
      }

      // Whether the program has the type of a class under the path, and the
      // engine says about it what `expected` asks for.
      template < typename Type >
      auto
        holds( Address type, std::string_view path,
               auto ( Reader::*read )( Object const & )->std::optional< Type >,
               std::predicate< Type const & > auto expected ) -> bool {
        auto const object = header( find( type, path ) );
        auto const told   = object ? ( this->*read )( *object ) : std::nullopt;

        return told && expected( *told );
      }

      // Whether the address of a function, as a dump has it, is one of the
      // code of the program.
      [[nodiscard]] auto is_code( std::uintptr_t native ) const -> bool {
        return native + engine_.slide - engine_.code < engine_.code_size;
      }

      auto collect( ) -> Dump {
        Dump dump;

        dump.objects    = counts_.read;
        dump.unreadable = counts_.unreadable + untold_;

        for ( auto const &object : types_ ) {
          collect( dump, object );
        }

        return dump;
      }

      auto collect( Dump &dump, Object const &object ) -> void {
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

      // What the objects of a class are: a class is told by the paths of the
      // classes that it extends, so that an object is told as it is read, when
      // the classes of the engine are not found yet. There is no answer when
      // the classes cannot be read or do not end. Either answer holds for the
      // dump: a class has many objects, and each would ask anew.
      auto kind( Address type ) -> std::optional< Kind > {
        auto const [ known, added ] = kinds_.try_emplace( type );

        if ( added ) {
          known->second = told_by( type );
        }

        return known->second;
      }

      auto told_by( Address type ) -> std::optional< Kind > {
        Address current = type;

        for ( std::size_t depth = 0; current != 0 && depth < deepest;
              ++depth ) {
          auto const own   = path( current );
          auto const super = sdk::read( current, unreal::structure::super );

          if ( own.empty( ) || !super ) {
            return std::nullopt;
          }

          if ( auto const found = kind_of( own ); found != Kind::other ) {
            return found;
          }

          current = *super;
        }

        // Behind the deepest class that an engine has, the classes went on.
        return current == 0 ? std::optional { Kind::other } : std::nullopt;
      }

      // Whether the object is still the one that the array had. The engine
      // destroys objects while they are read and puts others in their place,
      // so what was read of an object counts only when this holds afterwards.
      static auto is_unchanged( Object const &object ) -> bool {
        return read_object( object.address ) == object;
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

      Engine engine_;
      Names  names_;
      Counts counts_;

      // The objects that describe a type, in the order of the array, and each
      // by its address.
      std::vector< Object >                 types_;
      std::unordered_map< Address, Object > headers_;

      // How many objects have a class that cannot be told.
      std::size_t untold_ = 0;

      // The object that holds the default values of Object.
      std::optional< Object > default_;

      Core                                                 core_;
      std::unordered_map< Address, std::string >           paths_;
      std::unordered_map< Address, std::optional< Kind > > kinds_;
      std::unordered_map< Address, std::string >           property_classes_;
    };
  } // namespace

  auto dump( Engine const &engine ) -> std::expected< Dump, DumpError > {
    return Reader { engine }.run( );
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
      case defaults_differ :
        return "no default object of Object has the flag of one";
      case properties_differ :
        return "Vector is not there as three numbers of four bytes";
      case functions_differ :
        return "ExecuteUbergraph of Object is not there as the event of a "
               "script with one integer and code in the program";
      case enumerations_differ :
        return "EAxis is not there with None, X, Y, and Z from zero";
      case bits_differ :
        return "ARFilter is not there with flags of a byte each, or Actor "
               "with flags in bit fields";
      case targets_differ :
        return "ARFilter is not there with a list of names, or Actor with its "
               "owner and its way to spawn";
    }

    std::unreachable( );
  }
} // namespace dumper
