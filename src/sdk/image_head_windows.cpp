#include "sdk/image_head.hpp"

#include <cstddef>
#include <span>

// The linker gives this name to the start of each PE image.
extern "C" std::byte const __ImageBase[];

namespace dumper::sdk {
  auto image_head( ) -> std::span< std::byte const, image_head_size > {
    return std::span< std::byte const, image_head_size > { &__ImageBase[ 0 ],
                                                           image_head_size };
  }
} // namespace dumper::sdk
