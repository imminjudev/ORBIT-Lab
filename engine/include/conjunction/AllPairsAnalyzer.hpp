#pragma once

#include <vector>

#include "satellite/OMMParser.hpp"

#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"
#include "conjunction/EncounterAnalyzer.hpp"
#include "conjunction/CatalogConjunctionResult.hpp"

namespace orbit
{
    class AllPairsAnalyzer
    {
    private:
        AllPairsConfig config_;

        ConjunctionDetector detector_;
        ClosestApproachRefiner refiner_;
        EncounterAnalyzer encounterAnalyzer_;

    public:
        explicit AllPairsAnalyzer(
            const AllPairsConfig& config = {}
        );

        const AllPairsConfig& getConfig() const;

        // 중복 없는 위성 쌍의 개수
        static std::size_t calculatePairCount(
            std::size_t satelliteCount
        );

        // 전체 위성 카탈로그 분석
        CatalogConjunctionResult analyze(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        // 근접 접근 결과 정렬
        static void sortEncounters(
            std::vector<ConjunctionCharacteristics>&
                encounters
        );
    };
}