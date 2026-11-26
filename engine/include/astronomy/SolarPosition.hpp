
#pragma once

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

namespace orbit
{
    // 태양의 지평선 기준 조명 상태
    enum class TwilightType
    {
        Daylight,
        Civil,
        Nautical,
        Astronomical,
        Night
    };

    // 지구 중심 기준 태양 위치
    struct SolarPosition
    {
        // 근사 평균 적도 좌표 (km)
        Vector3 equatorialPosition;

        // 지구와 태양 사이의 거리
        double distanceAU{0.0};
        double distanceKm{0.0};

        // 적경 및 적위 (degrees)
        double rightAscension{0.0};
        double declination{0.0};

        // 계산 기준 시각
        TimeUtils::TimePoint timestamp{};
    };

    // 관측자 기준 태양 위치
    struct SolarObservation
    {
        double azimuth{0.0};
        double elevation{0.0};
        double range{0.0};

        bool azimuthDefined{true};

        TwilightType twilight{
            TwilightType::Daylight
        };

        // 태양 고도각 기준 어두움 판정
        bool isDarkEnough(
            double threshold = -6.0
        ) const
        {
            return elevation <= threshold;
        }
    };
}
