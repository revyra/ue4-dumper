add_library(core STATIC image.cpp)

# What a program may include. The headers next to the sources stay inside.
target_sources(core PUBLIC
  FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
  FILES "${PROJECT_SOURCE_DIR}/include/dumper/image.hpp"
)

target_link_libraries(core PRIVATE sdk utils)
