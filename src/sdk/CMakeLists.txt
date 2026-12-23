# What a system alone can answer is in a file that bears its name.
add_library(sdk STATIC image_head_macos.cpp)

target_link_libraries(sdk PUBLIC utils)
