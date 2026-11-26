
cmake_minimum_required(VERSION 3.20)

project(
    ORBIT_Lab
    VERSION 0.1.0
    LANGUAGES CXX
)

# C++ 표준 설정
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 실행 파일 생성
add_executable(orbit_engine
    src/main.cpp
    src/core/Vector3.cpp
    src/satellite/Satellite.cpp
    src/satellite/SatelliteState.cpp
    src/satellite/TLEParser.cpp
    src/satellite/OMMParser.cpp
)

# 헤더 파일 검색 경로
target_include_directories(orbit_engine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# 컴파일러 경고 설정
if(MSVC)
    target_compile_options(orbit_engine PRIVATE /W4 /utf-8)
else()
    target_compile_options(orbit_engine PRIVATE
        -Wall -Wextra -Wpedantic
    )
endif()
