add_library(core STATIC archive.cpp dump.cpp json.cpp names.cpp)

target_link_libraries(core PRIVATE sdk utils)
