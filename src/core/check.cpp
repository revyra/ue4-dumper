#include "core/check.hpp"

#include "core/dump.hpp"
#include "core/match.hpp"
#include "core/objects.hpp"
#include "core/types.hpp"
#include "sdk/known.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace dumper {
  namespace {
    namespace unreal = sdk::unreal;
    namespace known  = sdk::unreal::known;

    using sdk::Address;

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

    auto refuse( DumpError error ) -> std::unexpected< Refusal > {
      return std::unexpected( Refusal { .reason = error } );
    }

    auto refuse( std::string_view path, Difference difference )
      -> std::unexpected< Refusal > {
      return std::unexpected( Refusal {
        .reason = TypeMismatch { .path = path, .difference = difference },
      } );
    }

    class Check {
    public:
      Check( Found const &found, Types &types, Engine const &engine ) :
        found_ { found },
        types_ { &types },
        engine_ { engine } { }

      [[nodiscard]] auto run( ) -> std::expected< void, Refusal > {
        return find_core( ).and_then(
          [ this ]( Core const &core ) -> std::expected< void, Refusal > {
            core_ = core;

            return verify( );
          } );
      }

    private:
      // The type of a class that has the path. None when the program has none.
      auto find( Address type, std::string_view wanted )
        -> std::optional< Object > {
        auto const found = std::ranges::find_if(
          found_.types, [ & ]( Object const &object ) -> bool {
            return object.type == type
                && types_->paths( ).of( object.address ) == wanted;
          } );

        return found == found_.types.end( ) ? std::nullopt
                                            : std::optional { *found };
      }

      auto find_core( ) -> std::expected< Core, Refusal > {
        // The class of all classes is the one object that is its own class.
        auto const self = std::ranges::find_if(
          found_.types, []( Object const &object ) -> bool {
            return object.type == object.address;
          } );

        if ( self == found_.types.end( )
             || types_->paths( ).of( self->address ) != known::first::type ) {
          return refuse( DumpError::class_of_classes_missing );
        }

        auto const type        = self->address;
        auto const object      = find( type, known::first::object );
        auto const field       = find( type, known::first::field );
        auto const structure   = find( type, known::first::structure );
        auto const script      = find( type, known::first::script_struct );
        auto const function    = find( type, known::first::function );
        auto const enumeration = find( type, known::first::enumeration );

        if ( !object || !field || !structure || !script || !function
             || !enumeration ) {
          return refuse( DumpError::core_class_missing );
        }

        return Core {
          .object        = object->address,
          .field         = field->address,
          .structure     = structure->address,
          .type          = type,
          .script_struct = script->address,
          .function      = function->address,
          .enumeration   = enumeration->address,
        };
      }

      auto verify( ) -> std::expected< void, Refusal > {
        if ( !extends( ) ) {
          return refuse( DumpError::inheritance_differs );
        }

        if ( !states_sizes( ) ) {
          return refuse( DumpError::sizes_differ );
        }

        // The classes were found among the objects without the flag of a
        // default object, so the flag is on the one and on none of the others.
        if ( !found_.default_object
             || found_.default_object->type != core_.object ) {
          return refuse( DumpError::defaults_differ );
        }

        return structs( core_.script_struct, known::structs )
          .and_then( [ this ] -> std::expected< void, Refusal > {
            return structs( core_.type, known::classes );
          } )
          .and_then( [ this ] -> std::expected< void, Refusal > {
            return functions( );
          } )
          .and_then( [ this ] -> std::expected< void, Refusal > {
            return enumerations( );
          } );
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

      // What the engine says about the type of a class under the path. None
      // when the program has no such type, or it cannot be read.
      template < std::invocable< Types &, Object const & > Read >
      auto told( Address type, std::string_view path, Read read )
        -> std::invoke_result_t< Read, Types &, Object const & > {
        auto const object = find( type, path );

        if ( !object ) {
          return std::nullopt;
        }

        return std::invoke( read, *types_, *object );
      }

      // Holds the structs of one class of types against what every game has
      // them as.
      auto structs( Address type, std::span< known::Struct const > expected )
        -> std::expected< void, Refusal > {
        for ( auto const &known : expected ) {
          auto const read = told( type, known.path, &Types::structure );

          // A struct that is not there differs in all that it has.
          auto const differs = read ? mismatch( *read, known )
                                    : std::optional { Difference::properties };

          if ( differs ) {
            return refuse( known.path, *differs );
          }
        }

        return {};
      }

      auto functions( ) -> std::expected< void, Refusal > {
        for ( auto const &known : known::functions ) {
          auto const read
            = told( core_.function, known.path, &Types::function );

          if ( !read || !matches( *read, known ) || !is_code( read->native ) ) {
            return refuse( known.path, Difference::function );
          }
        }

        return {};
      }

      auto enumerations( ) -> std::expected< void, Refusal > {
        for ( auto const &known : known::enumerations ) {
          auto const read
            = told( core_.enumeration, known.path, &Types::enumeration );

          if ( !read || !matches( *read, known ) ) {
            return refuse( known.path, Difference::constants );
          }
        }

        return {};
      }

      // Whether the address of a function, as a dump has it, is one of the
      // code of the program.
      [[nodiscard]] auto is_code( std::uintptr_t native ) const -> bool {
        return native - engine_.code < engine_.code_size;
      }

      Found  found_;
      Types *types_;
      Engine engine_;
      Core   core_;
    };
  } // namespace

  auto check( Found const &found, Types &types, Engine const &engine )
    -> std::expected< void, Refusal > {
    return Check { found, types, engine }.run( );
  }
} // namespace dumper
