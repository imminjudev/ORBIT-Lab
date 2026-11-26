
#pragma once

#include <string>

#include "astronomy/SolarPosition.hpp"
#include "coordinates/GeodeticCoordinate.hpp"

namespace orbit
{
    class SolarPositionCalculator
    {
    private:
        // 각도를 0~360도 범위로 정규화
        static double normalizeDegrees(
            double angle
        );

    public:
        SolarPositionCalculator() = delete;

        // 지구 중심 태양 위치 계산
        static SolarPosition calculate(
            const TimeUtils::TimePoint& time
        );

        // 근사 지구 고정 좌표 계산
        static Vector3 toECEF(
            const SolarPosition& sun
        );

        // 관측자 기준 태양 위치 계산
        static SolarObservation observe(
            const SolarPosition& sun,
            const GeodeticCoordinate& observer
        );

        // 태양 고도각으로 박명 상태 판정
        static TwilightType classifyTwilight(
            double solarElevation
        );

        // 박명 상태를 문자열로 변환
        static std::string twilightToString(
            TwilightType type
        );
    };
}
