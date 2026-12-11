cmake_minimum_required(VERSION 3.20)

project(ORBIT_Lab_LargeScale VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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

add_executable(
    accuracy_engine
    accuracy_main.cpp
)

add_executable(
    collision_benchmark_engine
    collision_benchmark_main.cpp
)

add_executable(
    parallel_collision_engine
    parallel_collision_main.cpp
)

add_executable(
    astronomy_benchmark_engine
    astronomy_benchmark_main.cpp
)

foreach(target
    large_scale_engine
    accuracy_engine
    collision_benchmark_engine
    parallel_collision_engine
    astronomy_benchmark_engine
)

    target_link_libraries(
        ${target} PRIVATE orbit_core
    )

    if(MSVC)
        target_compile_options(
            ${target} PRIVATE /W4 /utf-8
        )
    else()
        target_compile_options(
            ${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
        )
    endif()

endforeach()