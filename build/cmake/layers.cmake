# Lists the targets that the directories of the project define, and not those of
# its dependencies.
function(own_targets result)
  set(found "")
  set(directories "${PROJECT_SOURCE_DIR}")

  while(directories)
    list(POP_FRONT directories directory)
    get_property(children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    cmake_path(RELATIVE_PATH directory BASE_DIRECTORY "${PROJECT_SOURCE_DIR}" OUTPUT_VARIABLE path)

    list(APPEND directories ${children})

    if(NOT path MATCHES "^(src|tests)(/|$)")
      continue()
    endif()

    foreach(target IN LISTS targets)
      get_target_property(type ${target} TYPE)

      if(NOT type STREQUAL "UTILITY")
        list(APPEND found ${target})
      endif()
    endforeach()
  endwhile()

  set(${result} "${found}" PARENT_SCOPE)
endfunction()

# Leaves out the files below a directory that has a target of its own and lies
# below `directory`: a header has one owner, the target that is nearest above it.
function(without_nested result directory)
  set(kept "")

  foreach(file IN LISTS ARGN)
    set(nested FALSE)

    foreach(other IN LISTS target_directories)
      cmake_path(IS_PREFIX directory "${other}" below)
      cmake_path(IS_PREFIX other "${file}" inside)

      if(below AND inside AND NOT other STREQUAL directory)
        set(nested TRUE)
      endif()
    endforeach()

    if(NOT nested)
      list(APPEND kept "${file}")
    endif()
  endforeach()

  set(${result} "${kept}" PARENT_SCOPE)
endfunction()

# Refuses an #include that the link graph does not allow: a header of a target is
# open only to the targets that link to it. The map lists the headers and the links
# of each target, and Clang compares every #include with it. The headers stay plain
# text; no code is compiled as a module. Every object depends on the map, so a new
# header costs a full build.
function(enforce_layers)
  set(map_file "${PROJECT_BINARY_DIR}/layers/map.modulemap")
  set(map "")
  set(target_directories "")

  foreach(target IN LISTS ARGV)
    get_target_property(directory ${target} SOURCE_DIR)
    list(APPEND target_directories "${directory}")
  endforeach()

  list(REMOVE_DUPLICATES target_directories)

  foreach(target IN LISTS ARGV)
    get_target_property(directory ${target} SOURCE_DIR)
    get_target_property(public_headers ${target} HEADER_SET)
    get_target_property(type ${target} TYPE)

    file(GLOB_RECURSE fragments CONFIGURE_DEPENDS "${directory}/*.inl" "${directory}/*.ipp")
    file(GLOB_RECURSE headers CONFIGURE_DEPENDS
      "${directory}/*.h"
      "${directory}/*.hh"
      "${directory}/*.hpp"
      "${directory}/*.hxx"
    )
    without_nested(fragments "${directory}" ${fragments})
    without_nested(headers "${directory}" ${headers})

    if(public_headers)
      list(APPEND headers ${public_headers})
    endif()

    set(checked "")

    if(type STREQUAL "INTERFACE_LIBRARY")
      get_target_property(links ${target} INTERFACE_LINK_LIBRARIES)
    else()
      get_target_property(links ${target} LINK_LIBRARIES)
      list(APPEND checked ${target})
    endif()

    # Clang judges a header only while it compiles the target that owns it. This
    # source includes all of them, for those that no other source includes.
    if(headers)
      set(source "${PROJECT_BINARY_DIR}/layers/${target}.cpp")
      list(TRANSFORM headers REPLACE "(.+)" "#include \"\\1\"\n" OUTPUT_VARIABLE includes)
      string(JOIN "" includes ${includes})
      file(CONFIGURE OUTPUT "${source}" CONTENT "${includes}" @ONLY)

      add_library(${target}_headers OBJECT "${source}")
      set_target_properties(${target}_headers PROPERTIES CXX_CLANG_TIDY "")
      list(APPEND checked ${target}_headers)

      if(type STREQUAL "INTERFACE_LIBRARY")
        target_link_libraries(${target}_headers PRIVATE ${target})
      else()
        target_compile_definitions(${target}_headers PRIVATE
          "$<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS>"
        )
        target_include_directories(${target}_headers PRIVATE
          "$<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>"
        )
      endif()
    endif()

    foreach(owner IN LISTS checked)
      target_compile_options(${owner} PRIVATE
        "-fmodule-map-file=${map_file}"
        "-fmodule-name=${target}"
        -fmodules-decluse
        "SHELL:-Xclang -fno-cxx-modules"
      )
    endforeach()

    list(APPEND headers ${fragments})
    list(TRANSFORM headers REPLACE "(.+)" "  header \"\\1\"\n")
    string(JOIN "" headers ${headers})
    string(APPEND map "module ${target} {\n${headers}")

    foreach(link IN LISTS links)
      if(link IN_LIST ARGV)
        string(APPEND map "  use ${link}\n")
      endif()
    endforeach()

    string(APPEND map "}\n")
  endforeach()

  file(CONFIGURE OUTPUT "${map_file}" CONTENT "${map}" @ONLY)
endfunction()
