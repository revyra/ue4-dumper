add_library(utils STATIC json.cpp utf.cpp)

target_include_directories(utils PUBLIC "${PROJECT_SOURCE_DIR}/src")
