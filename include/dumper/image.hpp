#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace dumper {
  enum class Format : std::uint8_t {
    elf,
    mach_o,
    pe,
  };

  enum class Machine : std::uint8_t {
    arm64,
    x86_64,
    other,
  };

  struct Image {
    Format  format;
    Machine machine;

    friend auto operator== ( Image const &, Image const & ) -> bool = default;
  };

  enum class ImageError : std::uint8_t {
    truncated,
    unknown_format,
  };

  // Tells an executable image by the headers at its start.
  [[nodiscard]] auto identify( std::span< std::byte const > file )
    -> std::expected< Image, ImageError >;

  // Tells the image that holds this code: the program, or a shared library.
  [[nodiscard]] auto identify_self( ) -> std::expected< Image, ImageError >;

  [[nodiscard]] auto name( Format format ) -> std::string_view;
  [[nodiscard]] auto name( Machine machine ) -> std::string_view;
} // namespace dumper
