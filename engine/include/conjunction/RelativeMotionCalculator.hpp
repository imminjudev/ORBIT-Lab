
#pragma once

#include <string>

#include "satellite/SatelliteState.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotion.hpp"

namespace orbit
{
    class RelativeMotionCalculator
    {
    private:
        // 수치적으로 동일 위치로 처리할 거리
        static constexpr double
            DISTANCE_EPSILON = 1e-9;

        // 거리 변화율 판정 허용 오차
        static constexpr double
            RANGE_RATE_EPSILON = 1e-9;

    public:
        RelativeMotionCalculator() = delete;

        // 동일 시각, 동일 좌표계의
        // 두 위성 상태를 이용한 상대 운동 계산
        static RelativeMotion calculate(
            const SatelliteState& primary,
            const SatelliteState& secondary
        );

        // SGP4를 이용한 특정 시점 상대 운동 계산
        static RelativeMotion evaluate(
            const SGP4Propagator& primary,
            const SGP4Propagator& secondary,
            const TimeUtils::TimePoint& time
        );

        // 상대 운동 상태를 문자열로 변환
        static std::string motionStateToString(
            MotionState state
        );
    };
}
