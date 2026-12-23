# The library that a process loads. Its initializer is a source of the library
# itself: a linker takes an object out of an archive only when something refers to
# it, and nothing refers to an initializer.
add_library(bootstrap SHARED bootstrap_macos.cpp)

# The library exports nothing, so no source asks whether it is being built into it.
set_target_properties(bootstrap PROPERTIES
  DEFINE_SYMBOL ""
  OUTPUT_NAME "${PROJECT_NAME}"
)
target_link_libraries(bootstrap PRIVATE core)

install(TARGETS bootstrap)
