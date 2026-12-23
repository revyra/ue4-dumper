#pragma once

#include <cstddef>
#include <span>

namespace dumper::sdk {
  // Every system maps at least one page of an image from its start.
  inline constexpr std::size_t image_head_size = 4096;

  // The start in memory of the image that this code is linked into, a program
  // or a shared library. The headers of the image are there.
  [[nodiscard]] auto image_head( )
    -> std::span< std::byte const, image_head_size >;
} // namespace dumper::sdk
