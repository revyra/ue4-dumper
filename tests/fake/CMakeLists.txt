# An engine for the tests: the unit tests read it in their own process, and the
# host has it for the library to find.
add_library(fake STATIC world.cpp)

target_include_directories(fake PUBLIC "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(fake PUBLIC sdk utils)
