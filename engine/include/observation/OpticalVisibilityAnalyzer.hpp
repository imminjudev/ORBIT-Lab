
#pragma once

#include <vector>

#include "observation/Observer.hpp"
#include "observation/PassPrediction.hpp"
#include "observation/OpticalVisibility.hpp"

#include "propagation/SGP4Propagator.hpp"

namespace orbit
{
    class OpticalVisibilityAnalyzer
    {
    private:
        OpticalVisibilityConfig config_;

        // 광학 관측 경계 정밀 탐색
        OpticalVisibilityState refineBoundary(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const OpticalVisibilityState& left,
            const OpticalVisibilityState& right
        ) const;

    public:
        explicit OpticalVisibilityAnalyzer(
            const OpticalVisibilityConfig& config = {}
        );

        // 설정 반환
        const OpticalVisibilityConfig&
        getConfig() const;

        // 특정 시점의 광학 관측 상태 계산
        OpticalVisibilityState evaluate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& time
        ) const;

        // 하나의 위성 통과 분석
        std::vector<OpticalObservationWindow>
        analyzePass(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const PassPrediction& pass
        ) const;

        // 여러 위성 통과 분석
        std::vector<OpticalObservationWindow>
        analyzePasses(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const std::vector<PassPrediction>& passes
        ) const;
    };
}
