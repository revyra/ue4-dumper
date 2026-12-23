#include "core/known.hpp"

#include "core/dump.hpp"
#include "sdk/unreal.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

namespace dumper::known {
  namespace {
    namespace unreal = sdk::unreal;

    // Whether the property is one number of four bytes with the name, the
    // class, and the offset given, and with the flags as well.
    auto is_number( Property const &property, std::string_view name,
                    std::string_view type, std::int32_t offset,
                    std::uint64_t flags = 0 ) -> bool {
      auto const wanted = unreal::property::flag::number | flags;

      return property.name == name && property.type == type
          && property.offset == offset && property.size == 4
          && property.count == 1 && ( property.flags & wanted ) == wanted;
    }

    // The property of a name. Null when the struct has none.
    auto member( Struct const &read, std::string_view name )
      -> Property const * {
      auto const found
        = std::ranges::find( read.properties, name, &Property::name );

      return found == read.properties.end( ) ? nullptr : &*found;
    }

    auto flags_of( Struct const &read ) {
      return read.properties
           | std::views::filter( []( Property const &property ) -> bool {
               return property.type == "BoolProperty";
             } );
    }
  } // namespace

  auto is_vector( Struct const &read ) -> bool {
    using Member = std::pair< std::string_view, std::int32_t >;

    static constexpr std::array members {
      Member { "X", 0 },
      Member { "Y", 4 },
      Member { "Z", 8 },
    };

    return read.size == 12 && read.alignment == 4
        && std::ranges::equal(
             read.properties, members,
             []( Property const &property, Member const &member ) -> bool {
               return is_number( property, member.first, "FloatProperty",
                                 member.second );
             } );
  }

  auto is_event( Function const &read ) -> bool {
    namespace flag = unreal::function::flag;

    constexpr auto told = flag::native | flag::event | flag::script_event;

    return ( read.flags & told ) == ( flag::event | flag::script_event )
        && read.parameters_size == 4 && read.parameters.size( ) == 1
        && is_number( read.parameters.front( ), "EntryPoint", "IntProperty", 0,
                      unreal::property::flag::parameter );
  }

  auto is_axis( Enum const &read ) -> bool {
    static const std::array first {
      Constant { .name = "EAxis::None", .value = 0 },
      Constant {    .name = "EAxis::X", .value = 1 },
      Constant {    .name = "EAxis::Y", .value = 2 },
      Constant {    .name = "EAxis::Z", .value = 3 },
    };

    // The engine adds a constant of its own behind those of the program.
    return read.constants.size( ) >= first.size( )
        && std::ranges::equal(
             read.constants | std::views::take( first.size( ) ), first );
  }

  auto has_whole_flags( Struct const &read ) -> bool {
    // A view that filters looks for its first element when it is asked, and
    // keeps it, so it is not constant.
    auto flags = flags_of( read );

    return !flags.empty( )
        && std::ranges::all_of( flags, []( Property const &flag ) -> bool {
             return flag.size == 1 && !flag.bit.has_value( );
           } );
  }

  auto has_bit_fields( Struct const &read ) -> bool {
    // Where a flag of a bit field is: the offset and the bit.
    using Place = std::pair< std::int32_t, std::uint8_t >;

    std::vector< Place > places;

    for ( auto const &flag : flags_of( read ) ) {
      if ( !flag.bit ) {
        continue;
      }

      // The bit fields of an actor are of one byte, so the byte of a flag is
      // the one at its offset.
      if ( flag.size != 1 || flag.bit->byte != 0
           || !std::has_single_bit( flag.bit->mask ) ) {
        return false;
      }

      places.emplace_back( flag.offset, flag.bit->mask );
    }

    std::ranges::sort( places );

    return places.size( ) > 1
        && std::ranges::adjacent_find( places ) == places.end( );
  }

  auto lists_names( Struct const &read ) -> bool {
    auto const *const list = member( read, "PackageNames" );

    return list != nullptr && list->type == "ArrayProperty"
        && list->inner.size( ) == 1
        && list->inner.front( ).type == "NameProperty"
        && list->inner.front( ).size == sizeof( unreal::Name );
  }

  auto names_targets( Struct const &read ) -> bool {
    auto const *const owner  = member( read, "Owner" );
    auto const *const method = member( read, "SpawnCollisionHandlingMethod" );

    return owner != nullptr && owner->type == "ObjectProperty"
        && owner->target == path::actor && method != nullptr
        && method->type == "EnumProperty" && method->target == path::method
        && method->inner.size( ) == 1
        && method->inner.front( ).type == "ByteProperty";
  }
} // namespace dumper::known
