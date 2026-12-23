#include "sdk/memory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <doctest/doctest.h>
#include <optional>
#include <span>
#include <sys/mman.h>
#include <unistd.h>

namespace {
  namespace sdk = dumper::sdk;

  // The check that a layout is held to tells members that share a byte, a
  // member before the first place, and one that ends behind the last.
  static_assert( sdk::are_apart( 0, 12, sdk::Field< std::uint64_t, 4 > {},
                                 sdk::Field< std::uint32_t, 0 > {} ) );
  static_assert( !sdk::are_apart( 0, 8, sdk::Field< std::uint32_t, 0 > {},
                                  sdk::Field< std::uint32_t, 2 > {} ) );
  static_assert( !sdk::are_apart( 4, 16, sdk::Field< std::uint32_t, 0 > {},
                                  sdk::Field< std::uint32_t, 8 > {} ) );
  static_assert( !sdk::are_apart( 0, 8, sdk::Field< std::uint32_t, 0 > {},
                                  sdk::Field< std::uint64_t, 4 > {} ) );

  // Two pages, of which the second cannot be read.
  class Pages {
  public:
    Pages( ) :
      size_ { static_cast< std::size_t >( ::sysconf( _SC_PAGESIZE ) ) },
      start_ { map( 2 * size_ ) } {
      REQUIRE( start_ != MAP_FAILED );
      REQUIRE( ::mprotect( second( ).data( ), size_, PROT_NONE ) == 0 );
    }

    Pages( Pages const & )                      = delete;
    auto operator= ( Pages const & ) -> Pages & = delete;

    ~Pages( ) {
      ::munmap( start_, 2 * size_ );
    }

    // Where the page that cannot be read starts.
    [[nodiscard]] auto border( ) const -> sdk::Address {
      return reinterpret_cast< sdk::Address >( second( ).data( ) );
    }

  private:
    [[nodiscard]] static auto map( std::size_t size ) -> void * {
      return ::mmap( nullptr, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANON, -1, 0 );
    }

    [[nodiscard]] auto second( ) const -> std::span< std::byte > {
      return std::span { static_cast< std::byte * >( start_ ), 2 * size_ }
        .subspan( size_ );
    }

    std::size_t size_;
    void       *start_;
  };

  struct Pair {
    std::uint32_t first;
    std::uint32_t second;
  };

  constexpr sdk::Field< std::uint16_t, 2 > middle;
  constexpr sdk::Field< std::uint32_t, 4 > second;
} // namespace

TEST_CASE( "memory of the process is copied" ) {
  Pair const pair { .first = 0x1122'3344, .second = 0x5566'7788 };
  auto const address = reinterpret_cast< sdk::Address >( &pair );

  using Block = sdk::Block< sizeof( Pair ) >;

  auto const block = Block::at( address );

  CHECK( block.transform( []( Block const &copy ) -> std::uint32_t {
    return copy.get( second );
  } ) == 0x5566'7788 );
  CHECK( block.transform( []( Block const &copy ) -> std::uint16_t {
    return copy.get( middle );
  } ) == 0x1122 );
  CHECK( sdk::read( address, second ) == 0x5566'7788 );
}

TEST_CASE( "memory that is not mapped is refused, and nothing faults" ) {
  Pages const pages;

  std::array< std::byte, 8 > bytes {};

  CHECK( sdk::read_memory( pages.border( ) - 8, bytes ) );
  CHECK_FALSE( sdk::read_memory( pages.border( ) - 4, bytes ) );
  CHECK_FALSE( sdk::read_memory( pages.border( ), bytes ) );
  CHECK_FALSE( sdk::read_memory( 0, bytes ) );
  CHECK( sdk::read( 16, second ) == std::nullopt );
  CHECK_FALSE( sdk::Block< 8 >::at( pages.border( ) - 4 ).has_value( ) );
}

TEST_CASE( "nothing is read for an empty range" ) {
  CHECK( sdk::read_memory( 0, {} ) );
}
