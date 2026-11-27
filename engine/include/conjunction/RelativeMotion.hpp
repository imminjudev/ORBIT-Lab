
#pragma once

#include <optional>

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

namespace orbit
{
    // 두 위성의 상대 운동 상태
    enum class MotionState
    {
        Approaching,
        Separating,
        StationaryRange,
        Undefined
    };

    struct RelativeMotion
    {
        // 위성 식별 번호
        int primaryNoradId{0};
        int secondaryNoradId{0};

        // 상대 위치 벡터 (km)
        Vector3 relativePosition;

        // 상대 속도 벡터 (km/s)
        Vector3 relativeVelocity;

        // 두 위성 사이의 거리 (km)
        double distance{0.0};

        // 상대 속도 크기 (km/s)
        double relativeSpeed{0.0};

        // 거리 변화율 (km/s)
        // 동일 위치에서는 정의되지 않을 수 있음
        std::optional<double> rangeRate;

        // 상대 운동 상태
        MotionState motionState{
            MotionState::Undefined
        };

        // 계산 기준 시각
        TimeUtils::TimePoint timestamp{};

        bool isApproaching() const
        {
            return motionState ==
                MotionState::Approaching;
        }

        bool isSeparating() const
        {
            return motionState ==
                MotionState::Separating;
        }

        bool hasDefinedRangeRate() const
        {
            return rangeRate.has_value();
        }
    };
}
