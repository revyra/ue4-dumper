# An #include against the direction of the layers must be refused. The target has a
# directory of its own, because a target owns the headers of its directory.
add_library(upward OBJECT EXCLUDE_FROM_ALL upward.cpp)

target_link_libraries(upward PRIVATE utils)

add_test(NAME layers COMMAND "${CMAKE_COMMAND}" --build "${PROJECT_BINARY_DIR}" --target upward)

set_tests_properties(layers PROPERTIES
  PASS_REGULAR_EXPRESSION "module upward does not directly depend on a module exporting 'sdk/formats.hpp'"
)
