find_package(doctest REQUIRED)

add_executable(unit image_test.cpp)

target_link_libraries(unit PRIVATE core doctest::doctest)

if(NOT EXCEPTIONS)
  target_compile_definitions(unit PRIVATE DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS)
endif()

add_test(NAME unit COMMAND unit)

# The loader inserts the library into the host, and its initializer reads its own
# headers. A library that does not load, or one built for a wrong platform, shows
# here.
set(machine_arm64 arm64)
set(machine_x86_64 x86-64)

add_subdirectory(host)

add_test(NAME load COMMAND host)

set_tests_properties(load PROPERTIES
  ENVIRONMENT "DYLD_INSERT_LIBRARIES=$<TARGET_FILE:bootstrap>"
  PASS_REGULAR_EXPRESSION "^Mach-O ${machine_${CMAKE_OSX_ARCHITECTURES}}\n$"
)

add_subdirectory(layers)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/include/*.hpp"
  "${PROJECT_SOURCE_DIR}/src/*.[ch]pp"
  "${PROJECT_SOURCE_DIR}/tests/*.[ch]pp"
)

add_test(NAME format COMMAND clang-format --dry-run --Werror ${sources})
