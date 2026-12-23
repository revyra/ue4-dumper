find_package(doctest REQUIRED)

add_executable(unit image_test.cpp)

target_link_libraries(unit PRIVATE core doctest::doctest)

if(NOT EXCEPTIONS)
  target_compile_definitions(unit PRIVATE DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS)
endif()

add_test(NAME unit COMMAND unit)

# The program reads its own headers, so a build for a wrong platform shows here.
# CTest compares either the output or the exit status, so there is a test of each.
set(format_Darwin Mach-O)
set(format_Linux ELF)
set(machine_aarch64 arm64)
set(machine_arm64 arm64)
set(machine_x86_64 x86-64)

if(APPLE)
  set(processor "${CMAKE_OSX_ARCHITECTURES}")
else()
  set(processor "${CMAKE_SYSTEM_PROCESSOR}")
endif()

add_test(NAME cli COMMAND cli)
add_test(NAME platform COMMAND cli)

set_tests_properties(platform PROPERTIES
  PASS_REGULAR_EXPRESSION "^${format_${CMAKE_SYSTEM_NAME}} ${machine_${processor}}\n$"
)

add_subdirectory(layers)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/apps/*.[ch]pp"
  "${PROJECT_SOURCE_DIR}/include/*.hpp"
  "${PROJECT_SOURCE_DIR}/src/*.[ch]pp"
  "${PROJECT_SOURCE_DIR}/tests/*.[ch]pp"
)

add_test(NAME format COMMAND clang-format --dry-run --Werror ${sources})
