#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dumper::sdk {
  // The program that the process runs, as the loader mapped it.
  struct MainImage {
    // The name of its file, without the directories.
    std::string name;

    // The identifier that its linker gave the build, when it gave one.
    std::optional< std::string > uuid;

    // What the loader added to each address of the file.
    std::uintptr_t slide = 0;

    // The segment of its code: where it starts in the addresses of the file,
    // and how long it is.
    std::uintptr_t code      = 0;
    std::size_t    code_size = 0;

    // Where the symbols asked for are in the process, in the order asked. There
    // is none for a name that the image does not define, or defines twice.
    std::vector< std::optional< std::uintptr_t > > symbols;
  };

  // The names are those of the symbol table: mangled, with the underscore that
  // the system puts in front. There is no image when its header or its symbol
  // table cannot be read.
  [[nodiscard]] auto main_image( std::span< std::string_view const > symbols )
    -> std::optional< MainImage >;
} // namespace dumper::sdk
