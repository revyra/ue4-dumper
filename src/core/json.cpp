#include "utils/json.hpp"

#include "core/dump.hpp"

#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace dumper {
  namespace {
    using utils::Json;

    // A set of bits or an address reads best in hexadecimal, and a parser that
    // keeps a number in a double would lose the upper bits of one.
    auto hex( Json &json, std::uint64_t value ) -> void {
      json.string( std::format( "{:#x}", value ) );
    }

    auto path_or_null( Json &json, std::string_view path ) -> void {
      if ( path.empty( ) ) {
        json.null( );
      } else {
        json.string( path );
      }
    }

    auto write( Json &json, std::span< Property const > properties ) -> void;

    auto write( Json &json, Property const &property ) -> void {
      json.begin_object( );
      json.key( "name" );
      json.string( property.name );
      json.key( "type" );
      json.string( property.type );
      json.key( "offset" );
      json.number( property.offset );
      json.key( "size" );
      json.number( property.size );
      json.key( "count" );
      json.number( property.count );
      json.key( "flags" );
      hex( json, property.flags );

      if ( !property.target.empty( ) ) {
        json.key( "target" );
        json.string( property.target );
      }

      if ( !property.meta.empty( ) ) {
        json.key( "meta" );
        json.string( property.meta );
      }

      if ( property.bit ) {
        json.key( "bit" );
        json.begin_object( );
        json.key( "byte" );
        json.number( property.bit->byte );
        json.key( "mask" );
        json.number( property.bit->mask );
        json.end_object( );
      }

      if ( !property.inner.empty( ) ) {
        json.key( "inner" );
        write( json, property.inner );
      }

      json.end_object( );
    }

    auto write( Json &json, std::span< Property const > properties ) -> void {
      json.begin_array( );

      for ( auto const &property : properties ) {
        write( json, property );
      }

      json.end_array( );
    }

    auto write( Json &json, Struct const &structure ) -> void {
      json.begin_object( );
      json.key( "path" );
      json.string( structure.path );
      json.key( "super" );
      path_or_null( json, structure.super );
      json.key( "size" );
      json.number( structure.size );
      json.key( "alignment" );
      json.number( structure.alignment );
      json.key( "properties" );
      write( json, structure.properties );
      json.end_object( );
    }

    auto write( Json &json, Function const &function ) -> void {
      json.begin_object( );
      json.key( "path" );
      json.string( function.path );
      json.key( "flags" );
      hex( json, function.flags );
      json.key( "native" );

      if ( function.native == 0 ) {
        json.null( );
      } else {
        hex( json, function.native );
      }

      json.key( "parameters_size" );
      json.number( function.parameters_size );
      json.key( "parameters" );
      write( json, function.parameters );
      json.end_object( );
    }

    auto write( Json &json, Enum const &enumeration ) -> void {
      json.begin_object( );
      json.key( "path" );
      json.string( enumeration.path );
      json.key( "constants" );
      json.begin_array( );

      for ( auto const &constant : enumeration.constants ) {
        json.begin_object( );
        json.key( "name" );
        json.string( constant.name );
        json.key( "value" );
        json.number( constant.value );
        json.end_object( );
      }

      json.end_array( );
      json.end_object( );
    }

    template < typename Type >
    auto write_all( Json &json, std::string_view name,
                    std::span< Type const > items ) -> void {
      json.key( name );
      json.begin_array( );

      for ( auto const &item : items ) {
        write( json, item );
      }

      json.end_array( );
    }
  } // namespace

  auto to_json( Dump const &dump, Source const &source ) -> std::string {
    Json json;

    json.begin_object( );
    json.key( "image" );
    json.begin_object( );
    json.key( "name" );
    json.string( source.name );
    json.key( "uuid" );
    path_or_null( json, source.uuid.value_or( std::string_view {} ) );
    json.end_object( );
    json.key( "objects" );
    json.number( dump.objects );
    json.key( "unreadable" );
    json.number( dump.unreadable );

    write_all< Struct >( json, "classes", dump.classes );
    write_all< Struct >( json, "structs", dump.structs );
    write_all< Function >( json, "functions", dump.functions );
    write_all< Enum >( json, "enums", dump.enums );

    json.end_object( );

    return std::move( json ).take( );
  }
} // namespace dumper
