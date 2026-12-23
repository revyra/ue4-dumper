#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>

namespace dumper::utils {
  // What may be made of foreign bytes: a type that any bytes are a value of. A
  // truth value is none, because a byte that is neither 0 nor 1 is no value of
  // it, and a pointer is none, because it invites the read through it that a
  // foreign pointer must not get.
  template < typename Type >
  concept Plain = std::is_trivially_copyable_v< Type >
               && !std::same_as< std::remove_cv_t< Type >, bool >
               && !std::is_pointer_v< Type >;

  // The object whose representation the bytes are, in the order of this
  // machine.
  template < Plain Type >
  [[nodiscard]] constexpr auto
    from_bytes( std::span< std::byte const, sizeof( Type ) > bytes ) -> Type {
    std::array< std::byte, sizeof( Type ) > raw {};

    std::ranges::copy( bytes, raw.begin( ) );

    return std::bit_cast< Type >( raw );
  }

  // The object at an offset. There is none when the bytes end before it does.
  template < Plain Type >
  [[nodiscard]] constexpr auto load( std::span< std::byte const > bytes,
                                     std::size_t                  offset )
    -> std::optional< Type > {
    if ( offset > bytes.size( ) || bytes.size( ) - offset < sizeof( Type ) ) {
      return std::nullopt;
    }

    return from_bytes< Type >(
      bytes.subspan( offset ).first< sizeof( Type ) >( ) );
  }

  // The bytes as records of one size, in their order. What is left behind the
  // last whole record is none. The library that the project builds with has no
  // std::views::chunk yet.
  template < std::size_t Size >
  [[nodiscard]] constexpr auto records( std::span< std::byte const > bytes ) {
    return std::views::iota( std::size_t { 0 }, bytes.size( ) / Size )
         | std::views::transform( [ bytes ]( std::size_t index )
                                    -> std::span< std::byte const, Size > {
             return bytes.subspan( index * Size ).template first< Size >( );
           } );
  }
} // namespace dumper::utils
