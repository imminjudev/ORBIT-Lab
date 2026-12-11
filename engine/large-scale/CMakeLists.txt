cmake_minimum_required(VERSION 3.20)

project(ORBIT_Lab_LargeScale VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 기존 ORBIT-Lab Core Engine 재사용
add_subdirectory(
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${CMAKE_CURRENT_BINARY_DIR}/orbit-core"
    EXCLUDE_FROM_ALL
)

add_executable(
    large_scale_engine
    main.cpp
    LargeScaleSimulation.cpp
)

target_link_libraries(
    large_scale_engine
    PRIVATE orbit_core
)

if(MSVC)
    target_compile_options(
        large_scale_engine PRIVATE
        /W4
        /utf-8
    )
else()
    target_compile_options(
        large_scale_engine PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()