
#pragma once

#include <chrono>

#include "core/Vector3.hpp"

namespace orbit
{
    struct SatelliteState
    {
        // 위성 식별번호
        int noradId{0};

        // 위치 벡터 (km)
        Vector3 position;

        // 속도 벡터 (km/s)
        Vector3 velocity;

        // 상태 계산 시각
        std::chrono::system_clock::time_point timestamp{};

        // 위성의 속력
        double getSpeed() const;

        // 지구 중심으로부터의 거리
        double getGeocentricDistance() const;
    };
}
