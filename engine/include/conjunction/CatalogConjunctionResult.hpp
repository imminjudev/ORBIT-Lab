#pragma once

#include <vector>
#include <cstddef>
#include <cstdint>

#include "conjunction/ConjunctionCharacteristics.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"

namespace orbit
{
    // 다중 위성 탐색 설정
    struct AllPairsConfig
    {
        ConjunctionSearchConfig search;

        RefinementMethod method{
            RefinementMethod::TernarySearch
        };

        // 순차 탐색의 초기 규모 제한
        std::size_t maxSatellites{100};
    };

    // 위성 쌍별 분석 요약
    struct PairConjunctionSummary
    {
        int primaryNoradId{0};
        int secondaryNoradId{0};

        double coarseMinimumDistanceKm{0.0};

        std::size_t samples{0};
        std::size_t localMinimumCandidates{0};

        std::size_t outsideThreshold{0};
        std::size_t unresolvedCandidates{0};
        std::size_t encounters{0};
    };

    // 전체 카탈로그 연산 통계
    struct CatalogConjunctionStatistics
    {
        std::size_t totalSatellites{0};
        std::size_t totalPairs{0};
        std::size_t analyzedPairs{0};

        std::size_t pairsWithEncounters{0};
        std::size_t pairsWithUnresolved{0};

        std::uint64_t localMinimumCandidates{0};
        std::uint64_t outsideThreshold{0};
        std::uint64_t unresolvedCandidates{0};
        std::uint64_t analyzedEncounters{0};

        std::uint64_t sampledPlateaus{0};
        std::uint64_t unconvergedSearches{0};
        std::uint64_t fallbackCount{0};

        // 위성 쌍 기준 연산 횟수
        std::uint64_t coarseEvaluations{0};
        std::uint64_t refinementEvaluations{0};
        std::uint64_t geometryEvaluations{0};
        std::uint64_t boundaryEvaluations{0};

        // 단계별 누적 실행 시간 (ms)
        double initializationTimeMs{0.0};
        double coarseTimeMs{0.0};
        double refinementTimeMs{0.0};
        double characteristicsTimeMs{0.0};
        double sortingTimeMs{0.0};
        double totalTimeMs{0.0};

        std::uint64_t getTotalPairEvaluations() const
        {
            return coarseEvaluations
                + refinementEvaluations
                + geometryEvaluations
                + boundaryEvaluations;
        }

        std::uint64_t getTotalSGP4Evaluations() const
        {
            return getTotalPairEvaluations() * 2;
        }
    };

    // 전체 위성 카탈로그의 근접 접근 분석 결과
    struct CatalogConjunctionResult
    {
        TimeUtils::TimePoint searchStart{};
        TimeUtils::TimePoint searchEnd{};

        AllPairsConfig config;

        // 정상적으로 정밀화된 근접 접근 결과
        std::vector<ConjunctionCharacteristics>
            encounters;

        // 평탄 구간 및 미수렴 결과
        std::vector<RefinementResult>
            unresolved;

        // 위성 쌍별 요약
        std::vector<PairConjunctionSummary>
            pairs;

        CatalogConjunctionStatistics statistics;

        bool hasEncounters() const
        {
            return !encounters.empty();
        }

        bool hasUnresolved() const
        {
            return !unresolved.empty();
        }
    };
}