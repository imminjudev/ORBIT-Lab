#pragma once

#include <cstddef>
#include <vector>

#include "optimization/CachedAllPairsAnalyzer.hpp"
#include "optimization/ThreadPool.hpp"

namespace orbit
{
    // SGP4 직접 계산의 동시성 정책
    enum class SGP4Concurrency
    {
        Guarded,
        Isolated
    };

    struct ParallelAllPairsConfig
    {
        AllPairsConfig analysis;

        std::size_t workerCount{
            ThreadPool::defaultWorkerCount()
        };

        std::size_t maxPayloadBytes{
            256ULL * 1024ULL * 1024ULL
        };

        SGP4Concurrency concurrency{
            SGP4Concurrency::Guarded
        };
    };

    struct ParallelAllPairsStatistics
    {
        ThreadPoolStatistics pool;

        std::size_t pairTasks{0};

        // 모든 작업의 실행 시간을 합한 값
        double accumulatedTaskMs{0.0};

        // 병렬 실행 구간의 실제 경과 시간
        double pairPhaseWallMs{0.0};

        double poolConstructionMs{0.0};

        double poolShutdownMs{0.0};

        double totalWallMs{0.0};
    };

    struct ParallelAllPairsResult
    {
        CachedAllPairsResult analysis;

        ParallelAllPairsStatistics parallel;
    };

    class ParallelAllPairsAnalyzer
    {
    private:
        ParallelAllPairsConfig config_;

    public:
        explicit ParallelAllPairsAnalyzer(
            const ParallelAllPairsConfig& config = {}
        );

        const ParallelAllPairsConfig&
        getConfig() const;

        ParallelAllPairsResult analyze(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        static bool validateAccounting(
            const ParallelAllPairsResult& result
        );
    };
}