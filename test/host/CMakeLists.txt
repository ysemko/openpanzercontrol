cmake_minimum_required(VERSION 3.22)

project(openpanzercontrol_host_tests LANGUAGES C CXX)

# Host tests and ESP32 firmware use the configured C++26 language dialect.
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

if(NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" OR
   NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    message(FATAL_ERROR "Host tests require a GNU or Clang compiler with sanitizer support")
endif()

add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
add_link_options(-fsanitize=address,undefined)

include(CTest)
include(dependencies.lock.cmake)
include(FetchContent)

set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ENABLE_CJSON_TEST OFF CACHE BOOL "" FORCE)
set(ENABLE_CJSON_UTILS OFF CACHE BOOL "" FORCE)
set(ENABLE_CJSON_UNINSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_TARGET_EXPORT OFF CACHE BOOL "" FORCE)
set(ENABLE_LOCALES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG "${DOCTEST_REVISION}"
)
FetchContent_Declare(
    cjson
    GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
    GIT_TAG "${CJSON_REVISION}"
)
FetchContent_MakeAvailable(doctest cjson)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../components/core" openpanzer_core_build)

add_executable(host_tests test_main.cpp)
target_include_directories(host_tests PRIVATE "${cjson_SOURCE_DIR}")
target_include_directories(host_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../components/core/include")
target_link_libraries(host_tests PRIVATE doctest::doctest cjson openpanzer_core)

add_test(NAME host_tests COMMAND host_tests)
