cmake_minimum_required(VERSION 3.16)

project(cs442_a01_u2023428 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)

add_library(cs442_a01_u2023428_robin_hood STATIC
  cs442_a01_u2023428_robin_hood_hash_set.cpp)

target_include_directories(cs442_a01_u2023428_robin_hood PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cs442_a01_u2023428_robin_hood PUBLIC Threads::Threads)
target_compile_options(cs442_a01_u2023428_robin_hood PRIVATE -Wall -Wextra)

add_executable(cs442_a01_u2023428_tests
  cs442_a01_u2023428_tests.cpp)

target_link_libraries(cs442_a01_u2023428_tests PRIVATE cs442_a01_u2023428_robin_hood)
target_compile_options(cs442_a01_u2023428_tests PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME robin_hood_hash_set COMMAND cs442_a01_u2023428_tests)
