# Clang is a cross-compiler by itself, so one compiler and one linker serve every
# platform. What differs is a triple, a sysroot, and the runtimes of the compiler,
# which the shells of flake.nix provide in the directory PLATFORMS.

set(PLATFORM "" CACHE STRING "What to build for, such as windows-x64. Empty is this machine")
set(CMAKE_LINKER_TYPE LLD CACHE STRING "The linker. Only LLD links for every platform")

# `system` is the C runtime of the target system. `static` puts musl into the
# program, which then runs on any distribution. `none` leaves it out: the program
# brings its entry point and memcpy, memmove, memset, memcmp, and strlen, and uses
# only those parts of the standard library that live in headers. The sysroot
# depends on the choice, so it is made here, and options.cmake has its flags.
set(C_RUNTIME system CACHE STRING "Where the C runtime comes from: system, static, or none")
set_property(CACHE C_RUNTIME PROPERTY STRINGS system static none)

list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES C_RUNTIME PLATFORM)

set(this_Darwin macos)
set(this_Linux linux)
set(this_aarch64 arm64)
set(this_arm64 arm64)
set(this_x86_64 x64)

if(PLATFORM)
  set(platform "${PLATFORM}")
else()
  set(platform "${this_${CMAKE_HOST_SYSTEM_NAME}}-${this_${CMAKE_HOST_SYSTEM_PROCESSOR}}")
endif()

if(NOT platform MATCHES "^(android|linux|macos|windows)-(arm64|x64)$")
  message(FATAL_ERROR "There is no platform ${platform}.")
endif()

set(system "${CMAKE_MATCH_1}")
set(machine "${CMAKE_MATCH_2}")

# Android brings a toolchain of its own, with the compiler of the NDK.
if(system STREQUAL "android")
  if(NOT DEFINED ENV{ANDROID_NDK_ROOT})
    message(FATAL_ERROR "There is no NDK. Enter `nix develop .#android` first.")
  endif()

  set(abi_arm64 arm64-v8a)
  set(abi_x64 x86_64)

  set(ANDROID_ABI "${abi_${machine}}")
  set(ANDROID_PLATFORM android-29 CACHE STRING "The oldest Android that the program runs on")
  set(ANDROID_STL c++_static)

  include("$ENV{ANDROID_NDK_ROOT}/build/cmake/android.toolchain.cmake")

  return()
endif()

set(libc gnu)

if(system STREQUAL "linux" AND C_RUNTIME STREQUAL "static")
  string(APPEND platform -static)
  set(libc musl)
endif()

if(NOT EXISTS "$ENV{PLATFORMS}/${platform}")
  message(FATAL_ERROR
    "There is no toolchain for ${platform}. `nix develop` has the one for this machine, "
    "`nix develop .#cross` those for others, and `nix develop .#static` those for static programs."
  )
endif()

file(REAL_PATH "$ENV{PLATFORMS}/${platform}" PLATFORM_ROOT)

# The flags below are a part of the compiler: CMAKE_CXX_FLAGS and the flags of the
# linker stay free for whoever builds. Those that only the linker reads would draw
# a warning from each compilation.
set(runtime "")

if(system STREQUAL "macos")
  set(apple_arm64 arm64)
  set(apple_x64 x86_64)

  set(CMAKE_OSX_ARCHITECTURES "${apple_${machine}}")
  set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0 CACHE STRING "The oldest macOS that the program runs on")
  set(CMAKE_OSX_SYSROOT "${PLATFORM_ROOT}/sysroot")

  # CMake looks for the tools of Apple here, which match the linker of Apple.
  set(CMAKE_AR llvm-ar)
  set(CMAKE_INSTALL_NAME_TOOL llvm-install-name-tool)
  set(CMAKE_STRIP llvm-strip)
else()
  set(processor_arm64 aarch64)
  set(processor_x64 x86_64)
  set(triple_linux "unknown-linux-${libc}")
  set(triple_windows w64-windows-gnu)

  set(CMAKE_CXX_COMPILER_TARGET "${processor_${machine}}-${triple_${system}}")
  set(CMAKE_SYSROOT "${PLATFORM_ROOT}/sysroot")
  list(APPEND runtime -stdlib=libc++ -rtlib=compiler-rt -unwindlib=libunwind)

  if(system STREQUAL "windows")
    # The C++ runtime goes into the program, and UCRT is a part of Windows. The
    # sysroots of Linux have no other libc++ than an archive.
    list(APPEND runtime -static)
  elseif(C_RUNTIME STREQUAL "system" AND PLATFORM)
    # The Clang of nixpkgs names no loader by itself, and a program without one
    # does not start. What ships takes the loader of its distribution.
    set(loader_arm64 /lib/ld-linux-aarch64.so.1)
    set(loader_x64 /lib64/ld-linux-x86-64.so.2)
    list(APPEND runtime "-Wl,--dynamic-linker=${loader_${machine}}")
  elseif(C_RUNTIME STREQUAL "system")
    # The loader of this machine may be older than the glibc of the sysroot, or
    # missing, as on NixOS. A program that stays here uses the one of its glibc.
    file(GLOB loader "${CMAKE_SYSROOT}/usr/lib/ld-linux-*.so.*")
    list(APPEND runtime "-Wl,--dynamic-linker=${loader},-rpath,${CMAKE_SYSROOT}/usr/lib")
  endif()

  if(PLATFORM)
    set(name_linux Linux)
    set(name_windows Windows)

    set(CMAKE_SYSTEM_NAME "${name_${system}}")
    set(CMAKE_SYSTEM_PROCESSOR "${processor_${machine}}")

    # A library of this machine is not one of the target.
    set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
  endif()
endif()

set(CMAKE_CXX_COMPILER
  clang++
  "-resource-dir=${PLATFORM_ROOT}/resource"
  --start-no-unused-arguments
  ${runtime}
  --end-no-unused-arguments
)

# CMake keeps the compiler of the first configuration, with its flags, and objects
# of two toolchains do not mix.
if(TOOLCHAIN AND NOT TOOLCHAIN STREQUAL "${CMAKE_CXX_COMPILER}")
  message(FATAL_ERROR "The toolchain, PLATFORM, or C_RUNTIME has changed. Configure again with `cmake --fresh`.")
endif()

set(TOOLCHAIN "${CMAKE_CXX_COMPILER}" CACHE INTERNAL "The compiler that this directory was configured with")
