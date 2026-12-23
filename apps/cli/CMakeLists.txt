add_executable(cli main.cpp)

set_target_properties(cli PROPERTIES OUTPUT_NAME "${PROJECT_NAME}")
target_link_libraries(cli PRIVATE core)

install(TARGETS cli)
