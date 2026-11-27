#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "conjunction/AllPairsAnalyzer.hpp"
#include "optimization/CacheStatistics.hpp"

namespace orbit
{
    // 캐싱 기반 전체 분석 결과
    struct CachedAllPairsResult
    {
        // 기존 분석 결과 형식 재사용
        CatalogConjunctionResult catalog;

        // 캐시 구축 통계
        CacheStatistics cacheStatistics;

        // 캐시 구축 이후 직접 호출한 SGP4 횟수
        std::uint64_t directSGP4Calls{0};

        // 전체 실제 SGP4 호출 횟수
        std::uint64_t getActualSGP4Calls() const
        {
            return cacheStatistics.sgp4Evaluations
                + directSGP4Calls;
        }

        // 기존 비캐싱 방식의 계산 횟수
        std::uint64_t getEquivalentUncachedCalls() const
        {
            return catalog.statistics
                .getTotalSGP4Evaluations();
        }

        std::uint64_t getEliminatedSGP4Calls() const
        {
            const auto before =
                getEquivalentUncachedCalls();

            const auto after =
                getActualSGP4Calls();

            return before >= after
                ? before - after
                : 0;
        }

        double getSGP4ReductionPercent() const
        {
            const auto before =
                getEquivalentUncachedCalls();

            if (before == 0)
            {
                return 0.0;
            }

            return (
                1.0 -
                static_cast<double>(
                    getActualSGP4Calls()
                ) /
                static_cast<double>(before)
            ) * 100.0;
        }
    };

    class CachedAllPairsAnalyzer
    {
    private:
        AllPairsConfig config_;

        std::size_t maxPayloadBytes_;

    public:
        explicit CachedAllPairsAnalyzer(
            const AllPairsConfig& config = {},
            std::size_t maxPayloadBytes =
                256ULL * 1024ULL * 1024ULL
        );

        const AllPairsConfig& getConfig() const;

        CachedAllPairsResult analyze(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        // 시간 측정값을 제외한
        // 알고리즘 내부 평가 통계 비교
        static bool sameWorkCounts(
            const CatalogConjunctionStatistics& a,
            const CatalogConjunctionStatistics& b
        );

        // 원본 근접 이벤트의 추가 기하학 정보 비교
        static bool sameEncounterDetails(
            const CatalogConjunctionResult& a,
            const CatalogConjunctionResult& b
        );

        // 실제 SGP4 호출 통계 검증
        static bool validateAccounting(
            const CachedAllPairsResult& result
        );
    };
}