#pragma once

namespace orbit
{
    // ====================================
    // 1. 적도 좌표계
    // ====================================

    struct EquatorialCoordinates
    {
        // 적경: degrees
        double rightAscensionDeg{0.0};

        // 적위: degrees
        double declinationDeg{0.0};

        // 천구 극점에서는 적경을 정의할 수 없음.
        bool rightAscensionDefined{true};

        double getRightAscensionHours() const
        {
            return rightAscensionDeg / 15.0;
        }
    };

    // ====================================
    // 2. 지평 좌표계
    // ====================================

    struct HorizontalCoordinates
    {
        // 북쪽 0도, 동쪽 90도,
        // 남쪽 180도, 서쪽 270도.
        double azimuthDeg{0.0};

        // 지평선 기준 각도.
        double altitudeDeg{0.0};

        // 천정과 천저에서는 방위각이 정의되지 않음.
        bool azimuthDefined{true};

        bool isAboveHorizon() const
        {
            return altitudeDeg > 0.0;
        }
    };

    // ====================================
    // 3. 항성시 정보
    // ====================================

    struct SiderealTime
    {
        double greenwichMeanDeg{0.0};

        double localMeanDeg{0.0};

        double getGreenwichMeanHours() const
        {
            return greenwichMeanDeg / 15.0;
        }

        double getLocalMeanHours() const
        {
            return localMeanDeg / 15.0;
        }
    };
}