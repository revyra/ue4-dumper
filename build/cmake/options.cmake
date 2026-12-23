# The flags that every object of a program must agree on: they decide its ABI, its
# runtime, and what the linker may drop. They hold for the whole tree, the sources
# of dependencies included, and only the project at the top sets them. A flag that
# CMake has a variable for is not repeated here; docs/readme.md lists those.

set(shipped "$<NOT:$<CONFIG:Debug>>")

# The choice of the C runtime is explained in toolchain.cmake, which makes it.
if(C_RUNTIME STREQUAL "static")
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Only Linux has a static C runtime. Elsewhere it is a part of the system.")
  endif()

  # musl gives a thread 128 KiB of stack unless the program asks for more. This is
  # what glibc gives it.
  add_link_options(
    "$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:-static-pie>"
    "LINKER:-z,stack-size=8388608"
  )
elseif(C_RUNTIME STREQUAL "none")
  if(APPLE)
    message(FATAL_ERROR "A program on macOS always has a C runtime: the kernel starts it through libSystem.")
  endif()

  add_compile_options(-fno-threadsafe-statics)
  add_link_options(-nostdlib)

  if(NOT WIN32)
    # Windows relocates each image that it loads. Elsewhere the C runtime does that
    # for a program, so without one the program needs a fixed address.
    add_link_options("$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:-no-pie>")

    # The atomics that arm64 calls out of line ask glibc what the processor can do.
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
      add_compile_options(-mno-outline-atomics)
    endif()
  endif()

  # The helpers of the compiler are not a part of the C runtime. Windows needs one
  # of them for each function with a large frame.
  file(GLOB helpers "${PLATFORM_ROOT}/resource/lib/*/libclang_rt.builtins-*.a")
  string(APPEND CMAKE_CXX_STANDARD_LIBRARIES " ${helpers}")
elseif(NOT C_RUNTIME STREQUAL "system")
  message(FATAL_ERROR "C_RUNTIME is ${C_RUNTIME}, and not one of system, static, and none.")
endif()

option(EXCEPTIONS "Let C++ code throw" ON)

if(NOT EXCEPTIONS OR C_RUNTIME STREQUAL "none")
  add_compile_options(-fno-exceptions)
endif()

option(RTTI "Keep the types that dynamic_cast and typeid ask for" ON)

if(NOT RTTI OR C_RUNTIME STREQUAL "none")
  add_compile_options(-fno-rtti)
endif()

set(SANITIZE "" CACHE STRING "Sanitizers to build with, such as address,undefined or thread")

if(SANITIZE)
  if(NOT C_RUNTIME STREQUAL "system")
    message(FATAL_ERROR "A sanitizer replaces functions of the C runtime of the system, and C_RUNTIME is ${C_RUNTIME}.")
  endif()

  if(SANITIZE MATCHES "memory")
    message(FATAL_ERROR "MemorySanitizer needs a libc++ that was built with it, and no sysroot has one.")
  endif()

  if(WIN32 AND SANITIZE MATCHES "address")
    message(FATAL_ERROR "On Windows AddressSanitizer lives in a DLL, and the sysroot has none.")
  endif()

  add_compile_options("-fsanitize=${SANITIZE}" -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options("-fsanitize=${SANITIZE}")
endif()

# The checks stop the program where it would otherwise run on with corrupted
# memory. They are cheap enough for what ships; a debug build adds the dear ones,
# which report through the C runtime.
option(HARDEN "Keep the checks of libc++, of the stack, and of the loader" ON)

if(HARDEN)
  add_compile_options("-ftrivial-auto-var-init=$<IF:${shipped},zero,pattern>")

  if(C_RUNTIME STREQUAL "none")
    add_compile_definitions(_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST)
  else()
    add_compile_definitions("_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_$<IF:${shipped},FAST,DEBUG>")
    add_compile_options(-fstack-protector-strong)
  endif()

  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_options(
      -fstack-clash-protection
      $<IF:$<STREQUAL:${CMAKE_SYSTEM_PROCESSOR},x86_64>,-fcf-protection=full,-mbranch-protection=standard>
    )
    add_link_options("LINKER:-z,relro,-z,now,-z,noexecstack,--as-needed")

    # The checked functions are a part of glibc, and they hide accesses from a
    # sanitizer.
    if(NOT SANITIZE AND C_RUNTIME STREQUAL "system")
      add_compile_options("$<${shipped}:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=3>")
    endif()
  endif()
endif()

# An archive gives the linker whole objects. Sections let it drop the functions of
# those objects that nothing calls, which is most of a static runtime. A build that
# asks for debug information keeps its symbols.
option(TRIM "Drop the code, the data, and the symbols that nothing reaches from what ships" ON)

if(TRIM)
  set(stripped "$<CONFIG:Release,MinSizeRel>")
  add_compile_options("$<${shipped}:-ffunction-sections;-fdata-sections>")

  if(APPLE)
    add_link_options("$<${shipped}:LINKER:-dead_strip>" "$<${stripped}:LINKER:-S,-x>")
  else()
    add_link_options("$<${shipped}:LINKER:--gc-sections>" "$<${stripped}:LINKER:--strip-all>")
  endif()
endif()

option(LINK_MAP "Write a map of each program: what is in it, and from which library" OFF)

if(LINK_MAP)
  set(map "${CMAKE_BINARY_DIR}/$<TARGET_PROPERTY:NAME>.map")

  if(APPLE)
    add_link_options("LINKER:-map,${map}")
  else()
    add_link_options("LINKER:-Map=${map}")
  endif()
endif()

# What ships does not tell where it was built.
add_compile_options("$<${shipped}:-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=>")
