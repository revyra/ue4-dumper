add_library(core STATIC
  archive.cpp
  check.cpp
  dump.cpp
  json.cpp
  known.cpp
  names.cpp
  objects.cpp
  paths.cpp
  types.cpp
)

target_link_libraries(core PRIVATE sdk utils)
