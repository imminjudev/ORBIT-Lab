
#pragma once

#include <string>

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

#include "satellite/SatelliteState.hpp"

#include "astronomy/SolarPosition.hpp"
#include "astronomy/EclipseState.hpp"

namespace orbit
{
    class EclipseCalculator
    {
    private:
        // 두 원의 중첩 면적 계산
        static double calculateOverlapArea(
            double radius1,
            double radius2,
            double separation
        );

    public:
        EclipseCalculator() = delete;

        // 위성과 태양의 상태로 조명 계산
        static EclipseState calculate(
            const SatelliteState& satellite,
            const SolarPosition& sun
        );

        // 동일 좌표계의 위치 벡터를 이용한 계산
        static EclipseState calculate(
            const Vector3& satellitePosition,
            const Vector3& sunPosition,
            const TimeUtils::TimePoint& time
        );

        // 조명 상태 문자열 변환
        static std::string typeToString(
            EclipseType type
        );
    };
}
