# The process that a test loads the library into.
add_executable(host host.cpp)

add_dependencies(host bootstrap)
target_link_libraries(host PRIVATE fake sdk)
