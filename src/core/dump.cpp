#include "core/dump.hpp"

#include "core/check.hpp"
#include "core/objects.hpp"
#include "core/paths.hpp"
#include "core/types.hpp"
#include "sdk/known.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace dumper {
  namespace {
    namespace first = sdk::unreal::known::first;

    using sdk::Address;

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
        Entry {          first::type,        Kind::type },
        Entry { first::script_struct,   Kind::structure },
        Entry {      first::function,    Kind::function },
        Entry {   first::enumeration, Kind::enumeration },
      };

      auto const *const found = std::ranges::find( table, path, &Entry::first );

      return found == table.end( ) ? Kind::other : found->second;
    }

    // One dump: the objects of the array, the ones among them that describe a
    // type, and what those say.
    class Reader {
    public:
      explicit Reader( Engine const &engine ) :
        engine_ { engine },
        types_ { engine } { }

      [[nodiscard]] auto run( ) -> std::expected< Dump, Refusal > {
        auto const counts = read_objects(
          engine_.objects, [ this ]( Object const &object ) -> void {
            sort( object );
          } );

        if ( !counts ) {
          return std::unexpected( Refusal {
            .reason = DumpError::objects_unreadable,
          } );
        }

        // A class was named when its first object came, which may be before
        // the class itself came and was kept. The engine may have put another
        // object there in between, so what a dump writes is named anew, by
        // what was kept.
        types_.paths( ).forget( );

        return check( { .types = kept_, .default_object = default_ }, types_,
                      engine_ )
          .transform( [ & ] -> Dump {
            return collect( *counts );
          } );
      }

    private:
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
          kept_.push_back( object );
          types_.paths( ).keep( object );
        } else {
          // An object of the program, which a dump has no word about.
        }
      }

      // Whether the object holds the default values of Object. The name
      // first: a program has thousands of default objects, and asking for the
      // path of each would keep them all.
      auto is_default_of_object( Object const &object ) -> bool {
        auto const name = types_.paths( ).text( object.name );

        return name && first::default_object.ends_with( *name )
            && types_.paths( ).of( object.address ) == first::default_object;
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
          auto const own = types_.paths( ).of( current );
          auto const super
            = sdk::read( current, sdk::unreal::structure::super );

          if ( !own || !super ) {
            return std::nullopt;
          }

          if ( auto const found = kind_of( *own ); found != Kind::other ) {
            return found;
          }

          current = *super;
        }

        // Behind the deepest class that an engine has, the classes went on.
        return current == 0 ? std::optional { Kind::other } : std::nullopt;
      }

      auto collect( Counts const &counts ) -> Dump {
        Dump dump;

        dump.objects    = counts.read;
        dump.unreadable = counts.unreadable + untold_;

        for ( auto const &object : kept_ ) {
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
            keep( dump.classes, types_.structure( object ), dump );

            break;
          case Kind::structure :
            keep( dump.structs, types_.structure( object ), dump );

            break;
          case Kind::function :
            keep( dump.functions, types_.function( object ), dump );

            break;
          case Kind::enumeration :
            keep( dump.enums, types_.enumeration( object ), dump );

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

      Engine engine_;
      Types  types_;

      // The objects that describe a type, in the order of the array.
      std::vector< Object > kept_;

      // How many objects have a class that cannot be told.
      std::size_t untold_ = 0;

      // The object that holds the default values of Object.
      std::optional< Object > default_;

      std::unordered_map< Address, std::optional< Kind > > kinds_;
    };
  } // namespace

  auto dump( Engine const &engine ) -> std::expected< Dump, Refusal > {
    return Reader { engine }.run( );
  }

  namespace {
    auto text_of( DumpError error ) -> std::string {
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
      }

      std::unreachable( );
    }

    auto text_of( TypeMismatch const &mismatch ) -> std::string {
      switch ( mismatch.difference ) {
        using enum Difference;

        case properties :
          return std::format( "{} is not there with the size and the "
                              "properties that every game has",
                              mismatch.path );
        case function :
          return std::format( "{} is not there with the flags, the parameters, "
                              "and the code in the program that every game has",
                              mismatch.path );
        case constants :
          return std::format(
            "{} is not there with the constants that every game has",
            mismatch.path );
        case bits :
          return std::format( "the flags of {} are not in the bytes and bits "
                              "that every game has them in",
                              mismatch.path );
        case targets :
          return std::format(
            "{} does not refer to what it refers to in every game",
            mismatch.path );
      }

      std::unreachable( );
    }
  } // namespace

  auto describe( Refusal const &refusal ) -> std::string {
    return std::visit(
      []( auto const &reason ) -> std::string {
        return text_of( reason );
      },
      refusal.reason );
  }
} // namespace dumper
