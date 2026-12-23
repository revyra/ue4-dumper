#pragma once

#include "utils/bytes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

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

  // A member of a structure that was copied as a part of a larger range. One
  // that lies outside of the structure does not compile.
  template < utils::Plain Type, std::size_t Offset, std::size_t Size >
    requires ( Size != std::dynamic_extent && Offset + sizeof( Type ) <= Size )
  [[nodiscard]] constexpr auto
    load( std::span< std::byte const, Size > structure,
          Field< Type, Offset > /*member*/ ) -> Type {
    return utils::from_bytes< Type >(
      structure.template subspan< Offset, sizeof( Type ) >( ) );
  }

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
    [[nodiscard]] auto get( Field< Type, Offset > member ) const -> Type {
      return load( std::span< std::byte const, Size > { bytes_ }, member );
    }

  private:
    Block( ) = default;

    std::array< std::byte, Size > bytes_ {};
  };

  // One value, read by itself.
  template < utils::Plain Type >
  [[nodiscard]] auto read( Address address ) -> std::optional< Type > {
    std::array< std::byte, sizeof( Type ) > bytes {};

    if ( !read_memory( address, bytes ) ) {
      return std::nullopt;
    }

    return utils::from_bytes< Type >( bytes );
  }

  // A copy of a range. There is none when a part of it cannot be read.
  [[nodiscard]] inline auto read_bytes( Address address, std::size_t size )
    -> std::optional< std::vector< std::byte > > {
    std::vector< std::byte > bytes( size );

    if ( !read_memory( address, bytes ) ) {
      return std::nullopt;
    }

    return bytes;
  }

  // One member, read by itself.
  template < utils::Plain Type, std::size_t Offset >
  [[nodiscard]] auto read( Address structure, Field< Type, Offset > /*member*/ )
    -> std::optional< Type > {
    return read< Type >( structure + Offset );
  }

} // namespace dumper::sdk
