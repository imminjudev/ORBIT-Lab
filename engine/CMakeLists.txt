cmake_minimum_required(VERSION 3.20)

project(
    ORBIT_Lab
    VERSION 0.3.0
    LANGUAGES CXX
)

# ====================================
# C++ Standard
# ====================================

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ====================================
# Thread Library
# ====================================

find_package(Threads REQUIRED)

# ====================================
# External SGP4 Library
# ====================================

add_library(sgp4 STATIC
    external/sgp4/SGP4.cpp
)

target_include_directories(sgp4 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/external/sgp4
)

# ====================================
# ORBIT Core Engine
# ====================================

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
    src/conjunction/ClosestApproachRefiner.cpp
    src/conjunction/EncounterAnalyzer.cpp
    src/conjunction/AllPairsAnalyzer.cpp
    src/conjunction/ConjunctionIntervalMerger.cpp
    src/conjunction/ConjunctionRiskClassifier.cpp
    src/conjunction/ConjunctionReportExporter.cpp
    src/conjunction/ConjunctionBenchmark.cpp

    src/optimization/SatelliteStateCache.cpp
    src/optimization/CachedAllPairsAnalyzer.cpp
    src/optimization/ThreadPool.cpp
)

target_include_directories(orbit_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(orbit_core PUBLIC
    sgp4
    Threads::Threads
)

# ====================================
# Applications
# ====================================

add_executable(orbit_engine
    src/main.cpp
)

add_executable(conjunction_engine
    src/conjunction_main.cpp
)

add_executable(tca_engine
    src/tca_main.cpp
)

add_executable(encounter_engine
    src/encounter_main.cpp
)

add_executable(all_pairs_engine
    src/all_pairs_main.cpp
)

add_executable(screening_engine
    src/screening_main.cpp
)

add_executable(benchmark_engine
    src/benchmark_main.cpp
)

add_executable(cache_engine
    src/cache_main.cpp
)

add_executable(cached_all_pairs_engine
    src/cached_all_pairs_main.cpp
)

add_executable(thread_pool_engine
    src/thread_pool_main.cpp
)

# ====================================
# Automated Tests
# ====================================

add_executable(sgp4_test
    tests/SGP4Test.cpp
)

add_executable(eclipse_test
    tests/EclipseTest.cpp
)

add_executable(observation_planner_test
    tests/ObservationPlannerTest.cpp
)

add_executable(relative_motion_test
    tests/RelativeMotionTest.cpp
)

add_executable(conjunction_detector_test
    tests/ConjunctionDetectorTest.cpp
)

add_executable(closest_approach_test
    tests/ClosestApproachTest.cpp
)

add_executable(encounter_analyzer_test
    tests/EncounterAnalyzerTest.cpp
)

add_executable(all_pairs_analyzer_test
    tests/AllPairsAnalyzerTest.cpp
)

add_executable(conjunction_risk_test
    tests/ConjunctionRiskTest.cpp
)

add_executable(conjunction_benchmark_test
    tests/ConjunctionBenchmarkTest.cpp
)

add_executable(satellite_state_cache_test
    tests/SatelliteStateCacheTest.cpp
)

add_executable(cached_all_pairs_analyzer_test
    tests/CachedAllPairsAnalyzerTest.cpp
)

add_executable(thread_pool_test
    tests/ThreadPoolTest.cpp
)

# ====================================
# Executable Targets
# ====================================

set(ORBIT_EXECUTABLES
    orbit_engine
    conjunction_engine
    tca_engine
    encounter_engine
    all_pairs_engine
    screening_engine
    benchmark_engine
    cache_engine
    cached_all_pairs_engine
    thread_pool_engine

    sgp4_test
    eclipse_test
    observation_planner_test
    relative_motion_test
    conjunction_detector_test
    closest_approach_test
    encounter_analyzer_test
    all_pairs_analyzer_test
    conjunction_risk_test
    conjunction_benchmark_test
    satellite_state_cache_test
    cached_all_pairs_analyzer_test
    thread_pool_test
)

# ====================================
# Link Executables
# ====================================

foreach(target ${ORBIT_EXECUTABLES})
    target_link_libraries(${target} PRIVATE
        orbit_core
    )
endforeach()

# ====================================
# Compiler Options
# ====================================

set(ORBIT_TARGETS
    orbit_core
    ${ORBIT_EXECUTABLES}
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

# ====================================
# CTest
# ====================================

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

add_test(
    NAME ClosestApproach_Verification
    COMMAND closest_approach_test
)

add_test(
    NAME EncounterAnalyzer_Verification
    COMMAND encounter_analyzer_test
)

add_test(
    NAME AllPairsAnalyzer_Verification
    COMMAND all_pairs_analyzer_test
)

add_test(
    NAME ConjunctionRisk_Verification
    COMMAND conjunction_risk_test
)

add_test(
    NAME ConjunctionBenchmark_Verification
    COMMAND conjunction_benchmark_test
)

add_test(
    NAME SatelliteStateCache_Verification
    COMMAND satellite_state_cache_test
)

add_test(
    NAME CachedAllPairsAnalyzer_Verification
    COMMAND cached_all_pairs_analyzer_test
)

add_test(
    NAME ThreadPool_Verification
    COMMAND thread_pool_test
)

set_tests_properties(
    SGP4_Verification
    Eclipse_Verification
    ObservationPlanner_Verification
    RelativeMotion_Verification
    ConjunctionDetector_Verification
    ClosestApproach_Verification
    EncounterAnalyzer_Verification
    AllPairsAnalyzer_Verification
    ConjunctionRisk_Verification
    ConjunctionBenchmark_Verification
    SatelliteStateCache_Verification
    CachedAllPairsAnalyzer_Verification
    ThreadPool_Verification

    PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

# 교착 상태 등으로 테스트가 무한 대기하는 상황 방지
set_tests_properties(
    ThreadPool_Verification

    PROPERTIES
    TIMEOUT 30
)