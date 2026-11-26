
#pragma once

#include <vector>
#include <ostream>

#include "satellite/OMMParser.hpp"

#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"
#include "observation/OpticalVisibilityAnalyzer.hpp"
#include "observation/ObservationPlan.hpp"

namespace orbit
{
    class ObservationPlanner
    {
    private:
        PassPredictor passPredictor_;

        OpticalVisibilityAnalyzer
            opticalAnalyzer_;

    public:
        explicit ObservationPlanner(
            const PassSearchConfig& passConfig = {},
            const OpticalVisibilityConfig&
                opticalConfig = {}
        );

        // 관측 후보 점수 계산
        static ObservationScore calculateScore(
            const OpticalObservationWindow& window
        );

        // 관측 계획 생성
        ObservationPlan generate(
            const std::vector<OMM>& satellites,
            const Observer& observer,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        // 점수순 정렬 및 순위 부여
        static void rankEntries(
            std::vector<ObservationPlanEntry>&
                entries
        );

        // CSV 결과 출력
        static void writeCSV(
            const ObservationPlan& plan,
            std::ostream& output
        );
    };
}
