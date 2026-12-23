#include "sdk/formats.hpp"
#include "sdk/image_head.hpp"
#include "utils/bytes.hpp"

#include <cstddef>
#include <cstdint>
#include <dumper/image.hpp>
#include <expected>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

namespace dumper {
  namespace {
    using Bytes  = std::span< std::byte const >;
    using Result = std::expected< Image, ImageError >;

    auto machine_of( sdk::elf::Machine machine ) -> Machine {
      switch ( machine ) {
        using enum sdk::elf::Machine;

        case aarch64 :
          return Machine::arm64;
        case x86_64 :
          return Machine::x86_64;
      }

      return Machine::other;
    }

    auto machine_of( sdk::mach_o::CpuType type ) -> Machine {
      switch ( type ) {
        using enum sdk::mach_o::CpuType;

        case arm64 :
          return Machine::arm64;
        case x86_64 :
          return Machine::x86_64;
      }

      return Machine::other;
    }

    auto machine_of( sdk::pe::Machine machine ) -> Machine {
      switch ( machine ) {
        using enum sdk::pe::Machine;

        case arm64 :
          return Machine::arm64;
        case amd64 :
          return Machine::x86_64;
      }

      return Machine::other;
    }

    // Reads the field that holds the machine, in the terms of its format.
    template < typename Field >
    auto image( Format format, Bytes file, std::size_t offset ) -> Result {
      using Integer = std::underlying_type_t< Field >;

      auto const field = utils::read_le< Integer >( file, offset );

      if ( !field ) {
        return std::unexpected( ImageError::truncated );
      }

      return Image {
        .format  = format,
        .machine = machine_of( Field { *field } ),
      };
    }

    auto pe_image( Bytes file ) -> Result {
      auto const header
        = utils::read_le< std::uint32_t >( file, sdk::pe::header_offset );

      if ( !header ) {
        return std::unexpected( ImageError::truncated );
      }

      auto const signature = utils::read_le< std::uint32_t >( file, *header );

      if ( !signature ) {
        return std::unexpected( ImageError::truncated );
      }

      if ( *signature != sdk::pe::signature ) {
        return std::unexpected( ImageError::unknown_format );
      }

      return image< sdk::pe::Machine >(
        Format::pe, file, std::size_t { *header } + sdk::pe::machine_offset );
    }
  } // namespace

  auto identify( Bytes file ) -> Result {
    auto const magic = utils::read_le< std::uint32_t >( file, 0 );

    if ( magic == sdk::elf::magic ) {
      return image< sdk::elf::Machine >( Format::elf, file,
                                         sdk::elf::machine_offset );
    }

    if ( magic == sdk::mach_o::magic ) {
      return image< sdk::mach_o::CpuType >( Format::mach_o, file,
                                            sdk::mach_o::cpu_type_offset );
    }

    if ( utils::read_le< std::uint16_t >( file, 0 ) == sdk::pe::dos_magic ) {
      return pe_image( file );
    }

    return std::unexpected( ImageError::unknown_format );
  }

  auto identify_self( ) -> Result {
    return identify( sdk::image_head( ) );
  }

  auto name( Format format ) -> std::string_view {
    switch ( format ) {
      using enum Format;

      case elf :
        return "ELF";
      case mach_o :
        return "Mach-O";
      case pe :
        return "PE";
    }

    std::unreachable( );
  }

  auto name( Machine machine ) -> std::string_view {
    switch ( machine ) {
      using enum Machine;

      case arm64 :
        return "arm64";
      case x86_64 :
        return "x86-64";
      case other :
        return "another machine";
    }

    std::unreachable( );
  }
} // namespace dumper
