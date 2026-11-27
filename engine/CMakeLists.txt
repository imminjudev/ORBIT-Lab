
cmake_minimum_required(VERSION 3.20)

project(
    ORBIT_Lab
    VERSION 0.2.0
    LANGUAGES CXX
)

# C++ Standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# External SGP4 Library
add_library(sgp4 STATIC
    external/sgp4/SGP4.cpp
)

target_include_directories(sgp4 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/external/sgp4
)

# ORBIT Core Engine
add_library(orbit_core STATIC

    src/core/Vector3.cpp
    src/core/TimeUtils.cpp

    src/satellite/Satellite.cpp
    src/satellite/SatelliteState.cpp
    src/satellite/TLEParser.cpp
    src/satellite/OMMParser.cpp

    src/propagation/SGP4Propagator.cpp

    src/coordinates/CoordinateTransform.cpp

    src/observation/Observer.cpp
    src/observation/PassPredictor.cpp
    src/observation/OpticalVisibilityAnalyzer.cpp
    src/observation/ObservationPlanner.cpp

    src/astronomy/SolarPositionCalculator.cpp
    src/astronomy/EclipseCalculator.cpp

    src/conjunction/RelativeMotionCalculator.cpp
    src/conjunction/ConjunctionDetector.cpp
)

target_include_directories(orbit_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(orbit_core PUBLIC
    sgp4
)

# Observation Application
add_executable(orbit_engine
    src/main.cpp
)

target_link_libraries(orbit_engine PRIVATE
    orbit_core
)

# Conjunction Application
add_executable(conjunction_engine
    src/conjunction_main.cpp
)

target_link_libraries(conjunction_engine PRIVATE
    orbit_core
)

# SGP4 Verification Test
add_executable(sgp4_test
    tests/SGP4Test.cpp
)

target_link_libraries(sgp4_test PRIVATE
    orbit_core
)

# Eclipse Verification Test
add_executable(eclipse_test
    tests/EclipseTest.cpp
)

target_link_libraries(eclipse_test PRIVATE
    orbit_core
)

# Observation Planner Verification Test
add_executable(observation_planner_test
    tests/ObservationPlannerTest.cpp
)

target_link_libraries(
    observation_planner_test PRIVATE
    orbit_core
)

# Relative Motion Verification Test
add_executable(relative_motion_test
    tests/RelativeMotionTest.cpp
)

target_link_libraries(
    relative_motion_test PRIVATE
    orbit_core
)

# Conjunction Detector Verification Test
add_executable(conjunction_detector_test
    tests/ConjunctionDetectorTest.cpp
)

target_link_libraries(
    conjunction_detector_test PRIVATE
    orbit_core
)

# Compiler Options
set(ORBIT_TARGETS
    orbit_core
    orbit_engine
    conjunction_engine
    sgp4_test
    eclipse_test
    observation_planner_test
    relative_motion_test
    conjunction_detector_test
)

if(MSVC)

    foreach(target ${ORBIT_TARGETS})

        target_compile_options(${target} PRIVATE
            /W4
            /utf-8
        )

    endforeach()

    target_compile_definitions(sgp4 PRIVATE
        _CRT_SECURE_NO_WARNINGS
    )

else()

    foreach(target ${ORBIT_TARGETS})

        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
        )

    endforeach()

endif()

# CTest
enable_testing()

add_test(
    NAME SGP4_Verification
    COMMAND sgp4_test
)

add_test(
    NAME Eclipse_Verification
    COMMAND eclipse_test
)

add_test(
    NAME ObservationPlanner_Verification
    COMMAND observation_planner_test
)

add_test(
    NAME RelativeMotion_Verification
    COMMAND relative_motion_test
)

add_test(
    NAME ConjunctionDetector_Verification
    COMMAND conjunction_detector_test
)

set_tests_properties(
    SGP4_Verification
    Eclipse_Verification
    ObservationPlanner_Verification
    RelativeMotion_Verification
    ConjunctionDetector_Verification

    PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
)
