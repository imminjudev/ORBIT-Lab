
#pragma once

#include <vector>
#include <string>

#include "core/TimeUtils.hpp"
#include "observation/Observer.hpp"
#include "observation/PassPrediction.hpp"
#include "propagation/SGP4Propagator.hpp"

namespace orbit
{
    struct PassSearchConfig
    {
        double minElevation{10.0};

        double stepSeconds{30.0};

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

        // 특정 시점의 관측 정보 계산
        PassEvent evaluate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& time
        ) const;

        // 최소 관측 고도각 충족 여부
        bool isVisible(
            const PassEvent& event
        ) const;

        // 일정 기간 동안 위성 통과 탐색
        std::vector<PassPrediction> predictPasses(
            const SGP4Propagator& propagator,
            const Observer& observer,
            int noradId,
            const std::string& satelliteName,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;
    };
}
