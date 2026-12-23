#pragma once

#include <cstddef>
#include <cstdint>

// The headers of executable files, as far as the project reads them. The
// offsets are in bytes, and the integers are little-endian.
namespace dumper::sdk {
  namespace elf {
    inline constexpr std::uint32_t magic          = 0x464C'457F;
    inline constexpr std::size_t   machine_offset = 18;

    enum class Machine : std::uint16_t {
      x86_64  = 62,
      aarch64 = 183,
    };
  } // namespace elf

  namespace mach_o {
    inline constexpr std::uint32_t magic           = 0xFEED'FACF;
    inline constexpr std::size_t   cpu_type_offset = 4;

    enum class CpuType : std::uint32_t {
      x86_64 = 0x0100'0007,
      arm64  = 0x0100'000C,
    };
  } // namespace mach_o

  namespace pe {
    inline constexpr std::uint16_t dos_magic = 0x5A4D;
    inline constexpr std::uint32_t signature = 0x0000'4550;

    // Where a file keeps the offset of its signature.
    inline constexpr std::size_t header_offset = 0x3C;

    // Counted from the signature.
    inline constexpr std::size_t machine_offset = 4;

    enum class Machine : std::uint16_t {
      amd64 = 0x8664,
      arm64 = 0xAA64,
    };
  } // namespace pe
} // namespace dumper::sdk
