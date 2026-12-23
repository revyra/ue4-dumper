#pragma once

#include "utils/bytes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// The memory of the process that the library is in. The engine changes it while
// the library reads, and a pointer in it may lead nowhere, so no read goes
// through a pointer: the system copies the bytes and refuses what is not
// mapped.
namespace dumper::sdk {
  using Address = std::uintptr_t;

  // Copies memory of this process. False when a part of it cannot be read.
  [[nodiscard]] auto read_memory( Address address, std::span< std::byte > into )
    -> bool;

  // A member of a foreign structure: its type, and where in the structure it
  // is.
  template < utils::Plain Type, std::size_t Offset >
  struct Field { };

  // A copy of a foreign structure, or of its start.
  template < std::size_t Size >
  class Block {
  public:
    // There is none when the structure cannot be read.
    [[nodiscard]] static auto at( Address address ) -> std::optional< Block > {
      Block block;

      if ( !read_memory( address, block.bytes_ ) ) {
        return std::nullopt;
      }

      return block;
    }

    // A member that lies outside of the copy does not compile.
    template < utils::Plain Type, std::size_t Offset >
      requires ( Offset + sizeof( Type ) <= Size )
    [[nodiscard]] auto get( Field< Type, Offset > /*member*/ ) const -> Type {
      auto const bytes = std::span< std::byte const, Size > { bytes_ };

      return utils::from_bytes< Type >(
        bytes.template subspan< Offset, sizeof( Type ) >( ) );
    }

  private:
    Block( ) = default;

    std::array< std::byte, Size > bytes_ {};
  };

  // One member, read by itself.
  template < utils::Plain Type, std::size_t Offset >
  [[nodiscard]] auto read( Address structure, Field< Type, Offset > /*member*/ )
    -> std::optional< Type > {
    auto const block = Block< sizeof( Type ) >::at( structure + Offset );

    if ( !block ) {
      return std::nullopt;
    }

    return block->get( Field< Type, 0 > {} );
  }

  // A member of a structure that was copied as a part of a larger range. There
  // is none when the bytes end before the member does.
  template < utils::Plain Type, std::size_t Offset >
  [[nodiscard]] constexpr auto load( std::span< std::byte const > structure,
                                     Field< Type, Offset > /*member*/ )
    -> std::optional< Type > {
    return utils::load< Type >( structure, Offset );
  }
} // namespace dumper::sdk
