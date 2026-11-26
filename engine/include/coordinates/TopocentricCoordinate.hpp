
#pragma once

namespace orbit
{
    struct TopocentricCoordinate
    {
        // 방위각 (degrees)
        double azimuth{0.0};

        // 고도각 (degrees)
        double elevation{0.0};

        // 관측자와 위성 사이의 거리 (km)
        double range{0.0};

        // 천정 및 천저에서 방위각 정의 여부
        bool azimuthDefined{true};

        // 지평선 위에 있는지 확인
        bool isAboveHorizon() const
        {
            return elevation > 0.0;
        }
    };
}
