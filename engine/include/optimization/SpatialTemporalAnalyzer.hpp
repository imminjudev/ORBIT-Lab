#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "conjunction/ConjunctionBenchmark.hpp"
#include "optimization/CachedAllPairsAnalyzer.hpp"
#include "optimization/SpatialTemporalScreener.hpp"
#include "optimization/ThreadPool.hpp"

namespace orbit
{
    struct SpatialTemporalAnalyzerConfig
    {
        AllPairsConfig analysis;

        SpatialTemporalConfig screening;

        std::size_t workerCount{4};

        std::size_t maxPayloadBytes{
            256ULL * 1024ULL * 1024ULL
        };

        // false: Guarded
        // true: Isolated
        bool isolatedSGP4{false};
    };

    struct SpatialTemporalAnalysisResult
    {
        CatalogConjunctionResult catalog;

        CacheStatistics cacheStatistics;

        SpatialTemporalScreeningResult screening;

        ThreadPoolStatistics pool;

        std::uint64_t directSGP4Calls{0};

        double poolConstructionMs{0.0};

        double pairPhaseWallMs{0.0};

        double poolShutdownMs{0.0};

        double totalWallMs{0.0};

        std::uint64_t getActualSGP4Calls() const;

        bool isFullCoverage() const;
    };

    struct SpatialTemporalAudit
    {
        ComparisonResult comparison;

        std::size_t expectedMissingSummaries{0};

        std::size_t missingPrunedSummaries{0};

        std::size_t missingPrunedUnresolved{0};

        std::size_t unexpectedDifferences{0};

        bool encounterDetailsMatch{false};

        bool accountingValid{false};

        // 근접 이벤트 및 분석한 후보의 결과 일치.
        bool matchesAnalyzedResults() const;

        // 제외된 쌍에서 미해결 결과도 누락되지 않았는지 확인.
        bool passes() const;
    };

    class SpatialTemporalAnalyzer
    {
    private:
        SpatialTemporalAnalyzerConfig config_;

    public:
        explicit SpatialTemporalAnalyzer(
            const SpatialTemporalAnalyzerConfig&
                config = {}
        );

        const SpatialTemporalAnalyzerConfig&
        getConfig() const;

        SpatialTemporalAnalysisResult analyze(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        static bool validateAccounting(
            const SpatialTemporalAnalysisResult& result
        );

        static SpatialTemporalAudit audit(
            const BenchmarkCase& baseline,
            const BenchmarkCase& screened,
            const SpatialTemporalAnalysisResult& result,
            const std::vector<OMM>& satellites
        );
    };
}