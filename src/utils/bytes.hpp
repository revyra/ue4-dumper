#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <optional>
#include <span>

namespace dumper::utils {
  // Reads a little-endian integer. There is none when the bytes end before it.
  template < std::integral Integer >
  [[nodiscard]] constexpr auto read_le( std::span< std::byte const > bytes,
                                        std::size_t                  offset )
    -> std::optional< Integer > {
    if ( offset > bytes.size( )
         || bytes.size( ) - offset < sizeof( Integer ) ) {
      return std::nullopt;
    }

    std::array< std::byte, sizeof( Integer ) > raw {};

    std::ranges::copy( bytes.subspan( offset, raw.size( ) ), raw.begin( ) );

    auto const value = std::bit_cast< Integer >( raw );

    if constexpr ( std::endian::native == std::endian::big ) {
      return std::byteswap( value );
    }

    return value;
  }
} // namespace dumper::utils
