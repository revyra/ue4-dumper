add_library(core STATIC dump.cpp json.cpp names.cpp)

target_link_libraries(core PRIVATE sdk utils)
