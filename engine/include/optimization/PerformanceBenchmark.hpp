#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "optimization/SpatialTemporalAnalyzer.hpp"

namespace orbit
{
    enum class PerformanceMode
    {
        Sequential = 0,
        Cached,
        ParallelGuarded,
        ParallelIsolated,
        SpatialTemporalBrute,
        SpatialTemporalHash
    };

    inline constexpr std::size_t PerformanceModeCount = 6;

    struct PerformanceBenchmarkConfig
    {
        AllPairsConfig analysis;

        std::size_t workerCount{12};

        std::size_t repetitions{30};

        std::size_t maxPayloadBytes{
            256ULL * 1024ULL * 1024ULL
        };

        std::optional<double> assumedMaxSpeedKmS{12.0};

        float maxLoadFactor{0.5f};
    };

    struct PerformanceRunResult
    {
        PerformanceMode mode{
            PerformanceMode::Sequential
        };

        std::size_t repetition{0};
        std::size_t executionOrder{0};
        std::size_t workers{1};

        double totalMs{0.0};
        double analysisMs{0.0};
        double postprocessingMs{0.0};
        double cacheBuildMs{0.0};
        double screeningMs{0.0};

        std::size_t cachePayloadBytes{0};
        std::size_t cacheReservedBytes{0};

        std::size_t totalPairs{0};
        std::size_t analyzedPairs{0};
        std::size_t prunedPairs{0};

        std::uint64_t actualSGP4Calls{0};
        std::uint64_t cacheSGP4Calls{0};
        std::uint64_t coarseEvaluations{0};
        std::uint64_t refinementEvaluations{0};
        std::uint64_t geometryEvaluations{0};
        std::uint64_t boundaryEvaluations{0};

        std::uint64_t screeningDistanceChecks{0};
        std::uint64_t screeningCellLookups{0};

        std::size_t submitted{0};
        std::size_t completed{0};
        std::size_t peakActive{0};

        std::size_t raw{0};
        std::size_t merged{0};
        std::size_t unresolved{0};

        std::size_t matchedRecords{0};
        std::size_t expectedMissingSummaries{0};
        std::size_t missingUnresolved{0};
        std::size_t unexpectedDifferences{0};

        bool fallback{false};
        bool accountingValid{false};
        bool baselineAgrees{false};
        bool repeatAgrees{false};
        bool candidateAgreement{true};

        bool passed() const;
    };

    struct PerformanceStatistics
    {
        PerformanceMode mode{
            PerformanceMode::Sequential
        };

        TimingStatistics timing;

        std::size_t workers{1};
        std::size_t passedRuns{0};

        double meanCacheBuildMs{0.0};
        double meanScreeningMs{0.0};

        std::optional<double> speedupVsSequential;
        std::optional<double> timeReductionPercent;

        // 병렬 All-Pairs에만 적용.
        std::optional<double> speedupVsCached;
        std::optional<double> parallelEfficiencyPercent;

        double sgp4ReductionPercent{0.0};
        double pairReductionPercent{0.0};
    };

    struct PerformanceBenchmarkResult
    {
        PerformanceBenchmarkConfig config;

        TimeUtils::TimePoint start{};
        TimeUtils::TimePoint end{};

        std::size_t satelliteCount{0};

        std::vector<PerformanceRunResult> runs;

        std::array<
            PerformanceStatistics,
            PerformanceModeCount
        > statistics;

        std::array<
            ComparisonResult,
            PerformanceModeCount
        > referenceComparisons;

        bool allPassed{false};
    };

    class PerformanceBenchmark
    {
    private:
        PerformanceBenchmarkConfig config_;

    public:
        explicit PerformanceBenchmark(
            const PerformanceBenchmarkConfig& config = {}
        );

        const PerformanceBenchmarkConfig&
        getConfig() const;

        static const char* modeName(
            PerformanceMode mode
        );

        static std::array<
            PerformanceMode,
            PerformanceModeCount
        > executionOrder(std::size_t repetition);

        PerformanceBenchmarkResult run(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;
    };
}