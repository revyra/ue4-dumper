cmake_minimum_required(VERSION 4.5)

project(dumper VERSION 0.1.0 LANGUAGES CXX)

# The toolchain reaches Linux and Windows, and the sources are written for macOS
# alone.
if(NOT APPLE)
  message(FATAL_ERROR
    "Only macOS is implemented. A preset of another system configures its toolchain and ends here."
  )
endif()

# A project that takes this one in does not build its tests.
option(BUILD_TESTING "Build the tests" ${PROJECT_IS_TOP_LEVEL})

if(PROJECT_IS_TOP_LEVEL)
  include(build/cmake/options.cmake)
endif()

include(build/cmake/layers.cmake)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

add_subdirectory(src/utils)
add_subdirectory(src/sdk)
add_subdirectory(src/core)
add_subdirectory(src/bootstrap)

if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()

# What follows holds for each target below src/ and tests/, and for none of a
# dependency.
own_targets(targets)
enforce_layers(${targets})

foreach(target IN LISTS targets)
  get_target_property(type ${target} TYPE)

  if(NOT type STREQUAL "INTERFACE_LIBRARY")
    target_compile_options(${target} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Wcast-align
      -Wconversion
      -Wdouble-promotion
      -Wextra-semi
      -Wformat=2
      -Wimplicit-fallthrough
      -Wnon-virtual-dtor
      -Wnull-dereference
      -Wold-style-cast
      -Woverloaded-virtual
      -Wshadow
      -Wsign-conversion
      -Wundef
      -Wunreachable-code
    )
  endif()
endforeach()
