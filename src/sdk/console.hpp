#pragma once

#include <string_view>

namespace dumper::sdk {
  // Writes to the standard error of the process, past the buffers of its stdio:
  // those belong to the program that the library is in.
  auto print( std::string_view text ) noexcept -> void;
} // namespace dumper::sdk
