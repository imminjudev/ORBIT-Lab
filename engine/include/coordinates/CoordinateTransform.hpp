
#pragma once

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"
#include "satellite/SatelliteState.hpp"
#include "coordinates/GeodeticCoordinate.hpp"
#include "coordinates/TopocentricCoordinate.hpp"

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

        // ECEF -> ENU
        static Vector3 ecefToENU(
            const Vector3& satellitePosition,
            const GeodeticCoordinate& observer
        );

        // ENU -> 관측 방향
        static TopocentricCoordinate enuToTopocentric(
            const Vector3& enu
        );

        // ECEF -> 관측 방향
        static TopocentricCoordinate ecefToTopocentric(
            const Vector3& satellitePosition,
            const GeodeticCoordinate& observer
        );
    };
}
