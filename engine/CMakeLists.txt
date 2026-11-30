cmake_minimum_required(VERSION 3.20)

project(ORBIT_Lab VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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

if(MSVC)
    target_compile_definitions(sgp4 PRIVATE
        _CRT_SECURE_NO_WARNINGS
    )
endif()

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
    src/astronomy/CelestialCoordinateTransform.cpp
    src/astronomy/AstronomicalTarget.cpp
    src/astronomy/TargetCatalog.cpp
    src/astronomy/TargetCatalogParser.cpp
    src/astronomy/PrecessionCalculator.cpp
    src/astronomy/TargetVisibilityAnalyzer.cpp

    # Step 33. Telescope Field of View
    src/astronomy/FieldOfView.cpp
    src/astronomy/Telescope.cpp
    src/astronomy/TelescopePointing.cpp
    src/astronomy/FOVGeometry.cpp

    # Step 34. Satellite FOV Crossing
    src/astronomy/SatelliteDirectionCalculator.cpp
    src/astronomy/FOVCrossingRefiner.cpp
    src/astronomy/FOVCrossingAnalyzer.cpp

    # Step 35. Exposure Interference
    src/astronomy/ExposureInterval.cpp
    src/astronomy/ObservationSession.cpp
    src/astronomy/InterferenceIntervalMerger.cpp
    src/astronomy/ExposureInterferenceAnalyzer.cpp

    # Step 36. Satellite Brightness Model
    src/astronomy/SatellitePhotometricProperties.cpp
    src/astronomy/SolarPhaseCalculator.cpp
    src/astronomy/AtmosphericExtinctionCalculator.cpp
    src/astronomy/SatelliteBrightnessCalculator.cpp
    src/astronomy/BrightnessInterferenceAnalyzer.cpp

    # Step 37. Observation Optimization
    src/astronomy/ObservationOptimizationRequest.cpp
    src/astronomy/ObservationVisibilityAnalyzer.cpp
    src/astronomy/ObservationScheduleScorer.cpp
    src/astronomy/ObservationOptimizationResult.cpp
    src/astronomy/ObservationScheduleOptimizer.cpp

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
    src/optimization/ParallelAllPairsAnalyzer.cpp
    src/optimization/SpatialGrid3D.cpp
    src/optimization/SpatialHash3D.cpp
    src/optimization/SpatialTemporalScreener.cpp
    src/optimization/SpatialTemporalAnalyzer.cpp
    src/optimization/PerformanceBenchmark.cpp
    src/optimization/PerformanceReportExporter.cpp
)

target_include_directories(orbit_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(orbit_core PUBLIC
    sgp4
    Threads::Threads
)

# ====================================
# Compiler Options
# ====================================

function(orbit_compiler_options target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /utf-8
        )
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
        )
    endif()
endfunction()

orbit_compiler_options(orbit_core)

# ====================================
# Executable Helper
# ====================================

function(orbit_executable target source)
    add_executable(${target} ${source})

    target_link_libraries(${target} PRIVATE
        orbit_core
    )

    orbit_compiler_options(${target})
endfunction()

# ====================================
# Applications
# ====================================

orbit_executable(orbit_engine src/main.cpp)
orbit_executable(conjunction_engine src/conjunction_main.cpp)
orbit_executable(tca_engine src/tca_main.cpp)
orbit_executable(encounter_engine src/encounter_main.cpp)
orbit_executable(all_pairs_engine src/all_pairs_main.cpp)
orbit_executable(screening_engine src/screening_main.cpp)
orbit_executable(benchmark_engine src/benchmark_main.cpp)
orbit_executable(cache_engine src/cache_main.cpp)
orbit_executable(cached_all_pairs_engine src/cached_all_pairs_main.cpp)
orbit_executable(thread_pool_engine src/thread_pool_main.cpp)
orbit_executable(parallel_all_pairs_engine src/parallel_all_pairs_main.cpp)
orbit_executable(spatial_grid_engine src/spatial_grid_main.cpp)
orbit_executable(spatial_hash_engine src/spatial_hash_main.cpp)
orbit_executable(spatial_temporal_engine src/spatial_temporal_main.cpp)
orbit_executable(performance_engine src/performance_main.cpp)
orbit_executable(celestial_engine src/celestial_main.cpp)
orbit_executable(target_engine src/target_main.cpp)
orbit_executable(fov_engine src/fov_main.cpp)
orbit_executable(crossing_engine src/crossing_main.cpp)
orbit_executable(exposure_engine src/exposure_main.cpp)
orbit_executable(brightness_engine src/brightness_main.cpp)

# Step 37. Observation Optimization
orbit_executable(optimization_engine src/optimization_main.cpp)

# ====================================
# Automated Tests
# ====================================

enable_testing()

function(orbit_test target source test_name)
    orbit_executable(${target} ${source})

    add_test(
        NAME ${test_name}
        COMMAND ${target}
    )

    set_tests_properties(
        ${test_name}
        PROPERTIES
        WORKING_DIRECTORY
        "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
endfunction()

orbit_test(sgp4_test tests/SGP4Test.cpp SGP4_Verification)

orbit_test(eclipse_test tests/EclipseTest.cpp Eclipse_Verification)

orbit_test(observation_planner_test tests/ObservationPlannerTest.cpp ObservationPlanner_Verification)

orbit_test(relative_motion_test tests/RelativeMotionTest.cpp RelativeMotion_Verification)

orbit_test(conjunction_detector_test tests/ConjunctionDetectorTest.cpp ConjunctionDetector_Verification)

orbit_test(closest_approach_test tests/ClosestApproachTest.cpp ClosestApproach_Verification)

orbit_test(encounter_analyzer_test tests/EncounterAnalyzerTest.cpp EncounterAnalyzer_Verification)

orbit_test(all_pairs_analyzer_test tests/AllPairsAnalyzerTest.cpp AllPairsAnalyzer_Verification)

orbit_test(conjunction_risk_test tests/ConjunctionRiskTest.cpp ConjunctionRisk_Verification)

orbit_test(conjunction_benchmark_test tests/ConjunctionBenchmarkTest.cpp ConjunctionBenchmark_Verification)

orbit_test(satellite_state_cache_test tests/SatelliteStateCacheTest.cpp SatelliteStateCache_Verification)

orbit_test(cached_all_pairs_analyzer_test tests/CachedAllPairsAnalyzerTest.cpp CachedAllPairsAnalyzer_Verification)

orbit_test(thread_pool_test tests/ThreadPoolTest.cpp ThreadPool_Verification)

orbit_test(parallel_all_pairs_analyzer_test tests/ParallelAllPairsAnalyzerTest.cpp ParallelAllPairsAnalyzer_Verification)

orbit_test(spatial_grid_test tests/SpatialGrid3DTest.cpp SpatialGrid3D_Verification)

orbit_test(spatial_hash_test tests/SpatialHash3DTest.cpp SpatialHash3D_Verification)

orbit_test(spatial_temporal_test tests/SpatialTemporalAnalyzerTest.cpp SpatialTemporalAnalyzer_Verification)

orbit_test(performance_test tests/PerformanceBenchmarkTest.cpp PerformanceBenchmark_Verification)

orbit_test(celestial_test tests/CelestialCoordinateTransformTest.cpp CelestialCoordinateTransform_Verification)

orbit_test(target_test tests/AstronomicalTargetTest.cpp AstronomicalTarget_Verification)

orbit_test(telescope_fov_test tests/TelescopeFOVTest.cpp TelescopeFOV_Verification)

orbit_test(fov_crossing_test tests/FOVCrossingTest.cpp FOVCrossing_Verification)

orbit_test(exposure_interference_test tests/ExposureInterferenceTest.cpp ExposureInterference_Verification)

orbit_test(satellite_brightness_test tests/SatelliteBrightnessTest.cpp SatelliteBrightness_Verification)

# Step 37. Observation Optimization
orbit_test(
    observation_optimization_test
    tests/ObservationOptimizationTest.cpp
    ObservationOptimization_Verification
)

# ====================================
# Test Timeouts
# ====================================

set_tests_properties(
    ThreadPool_Verification
    PROPERTIES TIMEOUT 30
)

set_tests_properties(
    ParallelAllPairsAnalyzer_Verification
    SpatialGrid3D_Verification
    SpatialHash3D_Verification
    SpatialTemporalAnalyzer_Verification
    PROPERTIES TIMEOUT 60
)

set_tests_properties(
    PerformanceBenchmark_Verification
    PROPERTIES TIMEOUT 120
)

set_tests_properties(
    CelestialCoordinateTransform_Verification
    AstronomicalTarget_Verification
    TelescopeFOV_Verification
    PROPERTIES TIMEOUT 30
)

set_tests_properties(
    FOVCrossing_Verification
    ExposureInterference_Verification
    SatelliteBrightness_Verification
    ObservationOptimization_Verification
    PROPERTIES TIMEOUT 60
)

# ====================================
# Step 38. Astronomy Interference Report
# ====================================

target_sources(orbit_core PRIVATE
    src/astronomy/AstronomySatelliteStatisticsCalculator.cpp
    src/astronomy/AstronomyReportGenerator.cpp
    src/astronomy/AstronomyCSVReportExporter.cpp
    src/astronomy/AstronomyJSONReportExporter.cpp
)

orbit_executable(
    astronomy_report_engine
    src/astronomy_report_main.cpp
)

orbit_test(
    astronomy_report_test
    tests/AstronomyReportTest.cpp
    AstronomyReport_Verification
)

set_tests_properties(
    AstronomyReport_Verification
    PROPERTIES TIMEOUT 60
)

# ====================================
# Step 58-B. Satellite Trajectory Engine
# ====================================

orbit_executable(
    trajectory_engine
    src/trajectory_main.cpp
)
