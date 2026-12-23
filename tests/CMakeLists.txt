find_package(doctest REQUIRED)

add_subdirectory(fake)
add_subdirectory(host)
add_subdirectory(layers)

add_executable(unit
  dump_test.cpp
  main.cpp
  match_test.cpp
  memory_test.cpp
  utils_test.cpp
)

target_link_libraries(unit PRIVATE core fake sdk utils doctest::doctest)

add_test(NAME unit COMMAND unit)

# The loader inserts the library into the host, the library finds the engine of
# the host by its symbols, and it leaves its dump where a process keeps what is
# temporary. The host ends well only when the dump is there, `output` reads the
# dump, and `unread` is the host with nobody to read what the library reports:
# a write into such a pipe ends a process that does not expect it.
foreach(run IN ITEMS load unread)
  set(output_${run} "${CMAKE_CURRENT_BINARY_DIR}/${run}")

  file(MAKE_DIRECTORY "${output_${run}}")
endforeach()

add_test(NAME load COMMAND host)
add_test(NAME output
  COMMAND "${CMAKE_COMMAND}" -D "dump=${output_load}/dumper-host.json" -P "${CMAKE_CURRENT_SOURCE_DIR}/output.cmake"
)
# The reader is gone before the host starts, and the status is the one of the host.
add_test(NAME unread
  COMMAND bash -c "set -o pipefail; ( sleep 0.2; exec \"$<TARGET_FILE:host>\" ) 2>&1 | true"
)

# A sanitizer reports to the standard error and may leave the status alone.
set_tests_properties(load PROPERTIES
  ENVIRONMENT "DYLD_INSERT_LIBRARIES=$<TARGET_FILE:bootstrap>;TMPDIR=${output_load}"
  FAIL_REGULAR_EXPRESSION "Sanitizer;dumper: gave up;dumper: this is not the engine;dumper: the engine "
  FIXTURES_SETUP dump
)
set_tests_properties(output PROPERTIES FIXTURES_REQUIRED dump)
set_tests_properties(unread PROPERTIES
  ENVIRONMENT "DYLD_INSERT_LIBRARIES=$<TARGET_FILE:bootstrap>;TMPDIR=${output_unread}"
)

file(GLOB_RECURSE sources CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/src/*.[ch]pp"
  "${PROJECT_SOURCE_DIR}/tests/*.[ch]pp"
)

add_test(NAME format COMMAND clang-format --dry-run --Werror ${sources})
