
#include "satellite/SatelliteState.hpp"

namespace orbit
{
    // 속도 벡터의 크기 계산
    double SatelliteState::getSpeed() const
    {
        return velocity.magnitude();
    }

    // 지구 중심으로부터의 거리 계산
    double SatelliteState::getGeocentricDistance() const
    {
        return position.magnitude();
    }
}
