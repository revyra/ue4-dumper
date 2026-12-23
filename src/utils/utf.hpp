#pragma once

#include <string>
#include <string_view>

namespace dumper::utils {
  // Transcodes UTF-16. A surrogate without its other half becomes U+FFFD.
  [[nodiscard]] auto to_utf8( std::u16string_view text ) -> std::string;
} // namespace dumper::utils
