
#pragma once

#include "core/TimeUtils.hpp"
#include "observation/Observer.hpp"
#include "observation/PassPrediction.hpp"
#include "propagation/SGP4Propagator.hpp"

namespace orbit
{
    // 위성 통과 탐색 설정
    struct PassSearchConfig
    {
        // 최소 관측 고도각 (degrees)
        double minElevation{10.0};

        // 초기 탐색 시간 간격 (seconds)
        double stepSeconds{30.0};

        // 경계 시각 탐색 정밀도 (seconds)
        double timeTolerance{0.1};
    };

    class PassPredictor
    {
    private:
        PassSearchConfig config_;

    public:
        explicit PassPredictor(
            const PassSearchConfig& config = {}
        );

        const PassSearchConfig&
        getConfig() const;

        // 특정 시점의 위성 관측 정보 계산
        PassEvent evaluate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& time
        ) const;

        // 최소 고도각 충족 여부
        bool isVisible(
            const PassEvent& event
        ) const;
    };
}
