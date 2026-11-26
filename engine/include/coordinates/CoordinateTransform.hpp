
#pragma once

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"
#include "satellite/SatelliteState.hpp"
#include "coordinates/GeodeticCoordinate.hpp"

namespace orbit
{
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

        static double calculateGMST(
            const TimeUtils::TimePoint& time
        );

        static Vector3 rotateZ(
            const Vector3& vector,
            double angle
        );

        static EarthFixedState temeToECEF(
            const SatelliteState& state
        );

        // ECEF -> Geodetic
        static GeodeticCoordinate ecefToGeodetic(
            const Vector3& position
        );

        // Geodetic -> ECEF
        static Vector3 geodeticToECEF(
            const GeodeticCoordinate& coordinate
        );
    };
}
