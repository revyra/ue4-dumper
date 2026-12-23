#include "sdk/image_head.hpp"

#include <cstddef>
#include <span>

// The linker gives this name to the start of each ELF image.
extern "C" std::byte const __ehdr_start[];

namespace dumper::sdk {
  auto image_head( ) -> std::span< std::byte const, image_head_size > {
    return std::span< std::byte const, image_head_size > { &__ehdr_start[ 0 ],
                                                           image_head_size };
  }
} // namespace dumper::sdk
