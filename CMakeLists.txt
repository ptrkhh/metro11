cmake_minimum_required(VERSION 3.25)
project(metro11 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus)
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

enable_testing()

add_executable(smoke_test tests/smoke_test.cpp)
target_include_directories(smoke_test PRIVATE tests)
add_test(NAME smoke_test COMMAND smoke_test)

add_subdirectory(prototypes/edge-spike)

add_subdirectory(src)
