cmake_minimum_required(VERSION 3.20)
project(ontograph CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

file(GLOB_RECURSE OG_LIB_SOURCES CONFIGURE_DEPENDS src/*.cpp)
list(FILTER OG_LIB_SOURCES EXCLUDE REGEX ".*/src/cli/.*")

find_package(Threads REQUIRED)

add_library(ontograph_core STATIC ${OG_LIB_SOURCES})
target_include_directories(ontograph_core PUBLIC src)
target_link_libraries(ontograph_core PUBLIC Threads::Threads)

add_executable(ontograph src/cli/main.cpp)
target_link_libraries(ontograph PRIVATE ontograph_core)
target_compile_definitions(ontograph PRIVATE OG_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

enable_testing()
file(GLOB OG_TEST_SOURCES CONFIGURE_DEPENDS tests/unit/*.cpp)
add_executable(ontograph_tests ${OG_TEST_SOURCES})
target_link_libraries(ontograph_tests PRIVATE ontograph_core)
target_compile_definitions(ontograph_tests PRIVATE OG_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME unit COMMAND ontograph_tests)
