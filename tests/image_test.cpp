#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <doctest/doctest.h>
#include <dumper/image.hpp>
#include <expected>
#include <span>
#include <vector>

namespace {
  using dumper::Format;
  using dumper::Image;
  using dumper::ImageError;
  using dumper::Machine;

  // A file of zeros that ends with one little-endian integer.
  class File {
  public:
    template < std::integral Integer >
    auto put( std::size_t offset, Integer value ) -> File & {
      bytes_.resize( std::max( bytes_.size( ), offset + sizeof( value ) ) );

      auto const field = std::span { bytes_ }.subspan( offset );

      std::ranges::copy( std::as_bytes( std::span { &value, 1 } ),
                         field.begin( ) );

      return *this;
    }

    [[nodiscard]] auto bytes( ) const -> std::span< std::byte const > {
      return bytes_;
    }

  private:
    std::vector< std::byte > bytes_;
  };

  auto elf( std::uint16_t machine ) -> File {
    return File {}.put( 0, std::uint32_t { 0x464C'457F } ).put( 18, machine );
  }

  auto mach_o( std::uint32_t type ) -> File {
    return File {}.put( 0, std::uint32_t { 0xFEED'FACF } ).put( 4, type );
  }

  auto pe( std::uint16_t machine ) -> File {
    return File {}
      .put( 0, std::uint16_t { 0x5A4D } )
      .put( 0x3C, std::uint32_t { 0x80 } )
      .put( 0x80, std::uint32_t { 0x0000'4550 } )
      .put( 0x84, machine );
  }

  auto image( Format format, Machine machine ) -> Image {
    return Image { .format = format, .machine = machine };
  }
} // namespace

TEST_CASE( "an image is told by its headers" ) {
  CHECK( dumper::identify( elf( 62 ).bytes( ) )
         == image( Format::elf, Machine::x86_64 ) );
  CHECK( dumper::identify( elf( 183 ).bytes( ) )
         == image( Format::elf, Machine::arm64 ) );
  CHECK( dumper::identify( mach_o( 0x0100'0007 ).bytes( ) )
         == image( Format::mach_o, Machine::x86_64 ) );
  CHECK( dumper::identify( mach_o( 0x0100'000C ).bytes( ) )
         == image( Format::mach_o, Machine::arm64 ) );
  CHECK( dumper::identify( pe( 0x8664 ).bytes( ) )
         == image( Format::pe, Machine::x86_64 ) );
  CHECK( dumper::identify( pe( 0xAA64 ).bytes( ) )
         == image( Format::pe, Machine::arm64 ) );
}

TEST_CASE( "a machine that the project does not name is another one" ) {
  CHECK( dumper::identify( elf( 243 ).bytes( ) )
         == image( Format::elf, Machine::other ) );
}

TEST_CASE( "an image that ends before its machine is truncated" ) {
  for ( auto const &file :
        { elf( 62 ), mach_o( 0x0100'0007 ), pe( 0x8664 ) } ) {
    auto const bytes = file.bytes( );

    // The magic of each format is in the first four bytes.
    for ( std::size_t length = 4; length < bytes.size( ); ++length ) {
      CAPTURE( length );
      CHECK( dumper::identify( bytes.first( length ) )
             == std::unexpected( ImageError::truncated ) );
    }
  }
}

TEST_CASE( "anything else has no known format" ) {
  auto const zeros    = File {}.put( 0, std::uint64_t { 0 } );
  auto const dos_file = pe( 0x8664 ).put( 0x80, std::uint32_t { 0 } );

  CHECK( dumper::identify( {} )
         == std::unexpected( ImageError::unknown_format ) );
  CHECK( dumper::identify( zeros.bytes( ) )
         == std::unexpected( ImageError::unknown_format ) );
  CHECK( dumper::identify( dos_file.bytes( ) )
         == std::unexpected( ImageError::unknown_format ) );
}
