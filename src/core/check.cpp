#include "core/check.hpp"

#include "core/dump.hpp"
#include "core/known.hpp"
#include "core/objects.hpp"
#include "core/types.hpp"
#include "sdk/memory.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

namespace dumper {
  namespace {
    namespace unreal = sdk::unreal;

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

    class Check {
    public:
      Check( Found const &found, Types &types, Engine const &engine ) :
        found_ { found },
        types_ { &types },
        engine_ { engine } { }

      [[nodiscard]] auto run( ) -> std::expected< void, DumpError > {
        return find_core( ).and_then(
          [ this ]( Core const &core ) -> std::expected< void, DumpError > {
            core_ = core;

            return verify( );
          } );
      }

    private:
      // The type of a class that has the path. Zero when there is none.
      auto find( Address type, std::string_view wanted ) -> Address {
        auto const found = std::ranges::find_if(
          found_.types, [ & ]( Object const &object ) -> bool {
            return object.type == type
                && types_->paths( ).of( object.address ) == wanted;
          } );

        return found == found_.types.end( ) ? 0 : found->address;
      }

      auto find_core( ) -> std::expected< Core, DumpError > {
        // The class of all classes is the one object that is its own class.
        auto const self = std::ranges::find_if(
          found_.types, []( Object const &object ) -> bool {
            return object.type == object.address;
          } );

        if ( self == found_.types.end( )
             || types_->paths( ).of( self->address ) != known::path::type ) {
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
        if ( !found_.default_object
             || found_.default_object->type != core_.object ) {
          return std::unexpected( defaults_differ );
        }

        if ( !holds( core_.script_struct, known::path::vector,
                     &Types::structure, known::is_vector ) ) {
          return std::unexpected( properties_differ );
        }

        if ( !holds( core_.function, known::path::event, &Types::function,
                     [ this ]( Function const &read ) -> bool {
                       return known::is_event( read ) && is_code( read.native );
                     } ) ) {
          return std::unexpected( functions_differ );
        }

        if ( !holds( core_.enumeration, known::path::axis, &Types::enumeration,
                     known::is_axis ) ) {
          return std::unexpected( enumerations_differ );
        }

        if ( !holds( core_.script_struct, known::path::filter,
                     &Types::structure, known::has_whole_flags )
             || !holds( core_.type, known::path::actor, &Types::structure,
                        known::has_bit_fields ) ) {
          return std::unexpected( bits_differ );
        }

        if ( !holds( core_.script_struct, known::path::filter,
                     &Types::structure, known::lists_names )
             || !holds( core_.type, known::path::actor, &Types::structure,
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
               auto ( Types::*read )( Object const & )->std::optional< Type >,
               std::predicate< Type const & > auto expected ) -> bool {
        auto const object = types_->paths( ).header( find( type, path ) );
        auto const told = object ? ( types_->*read )( *object ) : std::nullopt;

        return told && expected( *told );
      }

      // Whether the address of a function, as a dump has it, is one of the
      // code of the program.
      [[nodiscard]] auto is_code( std::uintptr_t native ) const -> bool {
        return native + engine_.slide - engine_.code < engine_.code_size;
      }

      Found  found_;
      Types *types_;
      Engine engine_;
      Core   core_;
    };
  } // namespace

  auto check( Found const &found, Types &types, Engine const &engine )
    -> std::expected< void, DumpError > {
    return Check { found, types, engine }.run( );
  }
} // namespace dumper
