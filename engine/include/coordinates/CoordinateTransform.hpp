
#pragma once

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"
#include "satellite/SatelliteState.hpp"

namespace orbit
{
    // 근사 지구 고정 좌표계 상태
    struct EarthFixedState
    {
        int noradId{0};

        Vector3 position;
        Vector3 velocity;

        TimeUtils::TimePoint timestamp{};
    };

    class CoordinateTransform
    {
    public:
        CoordinateTransform() = delete;

        // 그리니치 평균 항성시 (rad)
        static double calculateGMST(
            const TimeUtils::TimePoint& time
        );

        // Z축 기준 좌표계 회전
        static Vector3 rotateZ(
            const Vector3& vector,
            double angle
        );

        // TEME -> 근사 ECEF 변환
        static EarthFixedState temeToECEF(
            const SatelliteState& state
        );
    };
}
