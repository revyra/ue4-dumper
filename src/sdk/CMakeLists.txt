# A file for each system, so that no source chooses between them.
add_library(sdk STATIC
  $<$<PLATFORM_ID:Darwin>:image_head_macos.cpp>
  $<$<PLATFORM_ID:Linux,Android>:image_head_linux.cpp>
  $<$<PLATFORM_ID:Windows>:image_head_windows.cpp>
)

target_link_libraries(sdk PUBLIC utils)
