#pragma once

#include <functional>

#include "astronomy/ObservationOptimizationConfig.hpp"
#include "astronomy/ObservationVisibilityResult.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"
#include "astronomy/ObservationSession.hpp"
#include "observation/Observer.hpp"

namespace orbit
{
    class ObservationVisibilityAnalyzer
    {
    public:
        using TimePoint = TimeUtils::TimePoint;

        using Evaluator =
            std::function<ObservationVisibilitySample(
                const TimePoint&
            )>;

    private:
        ObservationOptimizationConfig config_;

        TargetVisibilityAnalyzer targetAnalyzer_;

        ObservationVisibilityResult analyzeInterval(
            const std::string& targetId,
            const TimePoint& start,
            const TimePoint& end,
            const Evaluator& evaluator,
            std::size_t& totalEvaluations
        ) const;

    public:
        explicit ObservationVisibilityAnalyzer(
            const ObservationOptimizationConfig& config = {}
        );

        const ObservationOptimizationConfig&
        getConfig() const noexcept;

        // 실제 천체 및 태양 고도 평가
        ObservationVisibilitySample evaluate(
            const AstronomicalTarget& target,
            const Observer& observer,
            const TimePoint& time
        ) const;

        // 합성 데이터 기반 관측 시간 범위 분석
        ObservationVisibilityResult analyze(
            const std::string& targetId,
            const TimePoint& start,
            const TimePoint& end,
            const Evaluator& evaluator
        ) const;

        // 실제 관측 시간 범위 분석
        ObservationVisibilityResult analyze(
            const AstronomicalTarget& target,
            const Observer& observer,
            const TimePoint& start,
            const TimePoint& end
        ) const;

        // 합성 데이터 기반 세션 분석
        SessionVisibilityResult analyze(
            const ObservationSession& session,
            const std::string& targetId,
            const Evaluator& evaluator
        ) const;

        // 실제 관측 세션 분석
        SessionVisibilityResult analyze(
            const ObservationSession& session,
            const AstronomicalTarget& target,
            const Observer& observer
        ) const;
    };
}