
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

# SGP4 외부 정적 라이브러리
add_library(sgp4 STATIC
    external/sgp4/SGP4.cpp
)

target_include_directories(sgp4 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/external/sgp4
)

# ORBIT Lab 실행 파일
add_executable(orbit_engine
    src/main.cpp
    src/core/Vector3.cpp
    src/core/TimeUtils.cpp
    src/satellite/Satellite.cpp
    src/satellite/SatelliteState.cpp
    src/satellite/TLEParser.cpp
    src/satellite/OMMParser.cpp
    src/propagation/SGP4Propagator.cpp
)

# 헤더 파일 검색 경로
target_include_directories(orbit_engine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# SGP4 라이브러리 연결
target_link_libraries(orbit_engine PRIVATE
    sgp4
)

# 컴파일러 경고 설정
if(MSVC)
    target_compile_options(orbit_engine PRIVATE
        /W4 /utf-8
    )

    target_compile_definitions(sgp4 PRIVATE
        _CRT_SECURE_NO_WARNINGS
    )
else()
    target_compile_options(orbit_engine PRIVATE
        -Wall -Wextra -Wpedantic
    )
endif()
