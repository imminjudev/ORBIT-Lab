
#include "coordinates/CoordinateTransform.hpp"
#include "core/Constants.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    using namespace constants;

    double CoordinateTransform::calculateGMST(
        const TimeUtils::TimePoint& time
    )
    {
        const double jd =
            TimeUtils::toJulianDate(time);

        const double t =
            (jd - 2451545.0) / 36525.0;

        const double gmstSeconds =
            67310.54841
            + (876600.0 * 3600.0
            + 8640184.812866) * t
            + 0.093104 * t * t
            - 6.2e-6 * t * t * t;

        double gmst = std::fmod(
            gmstSeconds * TWO_PI
                / SECONDS_PER_DAY,
            TWO_PI
        );

        if (gmst < 0.0)
        {
            gmst += TWO_PI;
        }

        return gmst;
    }

    Vector3 CoordinateTransform::rotateZ(
        const Vector3& vector,
        double angle
    )
    {
        const double c = std::cos(angle);
        const double s = std::sin(angle);

        return Vector3(
            c * vector.getX()
                + s * vector.getY(),

            -s * vector.getX()
                + c * vector.getY(),

            vector.getZ()
        );
    }

    EarthFixedState
    CoordinateTransform::temeToECEF(
        const SatelliteState& state
    )
    {
        const double gmst =
            calculateGMST(state.timestamp);

        const Vector3 position =
            rotateZ(state.position, gmst);

        const Vector3 rotatedVelocity =
            rotateZ(state.velocity, gmst);

        const Vector3 omega(
            0.0,
            0.0,
            EARTH_ROTATION_RATE
        );

        const Vector3 velocity =
            rotatedVelocity
            - omega.cross(position);

        EarthFixedState result;

        result.noradId = state.noradId;
        result.position = position;
        result.velocity = velocity;
        result.timestamp = state.timestamp;

        return result;
    }

    // ECEF -> Geodetic
    GeodeticCoordinate
    CoordinateTransform::ecefToGeodetic(
        const Vector3& position
    )
    {
        const double x = position.getX();
        const double y = position.getY();
        const double z = position.getZ();

        if (!std::isfinite(x) ||
            !std::isfinite(y) ||
            !std::isfinite(z))
        {
            throw std::invalid_argument(
                "Invalid ECEF position"
            );
        }

        const double p = std::hypot(x, y);

        constexpr double EPSILON = 1e-12;
        constexpr int MAX_ITERATIONS = 20;

        // Earth center / rotation axis
        if (p < EPSILON)
        {
            if (std::abs(z) < EPSILON)
            {
                throw std::invalid_argument(
                    "Geodetic coordinates undefined at origin"
                );
            }

            return GeodeticCoordinate{
                z > 0.0 ? 90.0 : -90.0,
                0.0,
                std::abs(z) - WGS84_B
            };
        }

        // Longitude
        const double longitude =
            std::atan2(y, x);

        // Initial latitude estimate
        double latitude = std::atan2(
            z,
            p * (1.0 - WGS84_E2)
        );

        bool converged = false;

        for (int i = 0;
             i < MAX_ITERATIONS;
             ++i)
        {
            const double sinLat =
                std::sin(latitude);

            const double N =
                WGS84_A / std::sqrt(
                    1.0 - WGS84_E2
                        * sinLat * sinLat
                );

            const double nextLatitude =
                std::atan2(
                    z + WGS84_E2 * N * sinLat,
                    p
                );

            const double difference =
                std::abs(
                    nextLatitude - latitude
                );

            latitude = nextLatitude;

            if (difference < EPSILON)
            {
                converged = true;
                break;
            }
        }

        if (!converged)
        {
            throw std::runtime_error(
                "Geodetic conversion did not converge"
            );
        }

        const double sinLat =
            std::sin(latitude);

        const double cosLat =
            std::cos(latitude);

        const double N =
            WGS84_A / std::sqrt(
                1.0 - WGS84_E2
                    * sinLat * sinLat
            );

        // Stable ellipsoidal height calculation
        const double altitude =
            p * cosLat
            + z * sinLat
            - N * (
                1.0 - WGS84_E2
                    * sinLat * sinLat
            );

        return GeodeticCoordinate{
            latitude * RAD_TO_DEG,
            longitude * RAD_TO_DEG,
            altitude
        };
    }

    // Geodetic -> ECEF
    Vector3 CoordinateTransform::geodeticToECEF(
        const GeodeticCoordinate& coordinate
    )
    {
        if (!std::isfinite(coordinate.latitude) ||
            !std::isfinite(coordinate.longitude) ||
            !std::isfinite(coordinate.altitude) ||
            coordinate.latitude < -90.0 ||
            coordinate.latitude > 90.0 ||
            coordinate.longitude < -180.0 ||
            coordinate.longitude > 180.0)
        {
            throw std::invalid_argument(
                "Invalid geodetic coordinates"
            );
        }

        const double lat =
            coordinate.latitude * DEG_TO_RAD;

        const double lon =
            coordinate.longitude * DEG_TO_RAD;

        const double h =
            coordinate.altitude;

        const double sinLat = std::sin(lat);
        const double cosLat = std::cos(lat);

        const double sinLon = std::sin(lon);
        const double cosLon = std::cos(lon);

        const double N =
            WGS84_A / std::sqrt(
                1.0 - WGS84_E2
                    * sinLat * sinLat
            );

        const double x =
            (N + h) * cosLat * cosLon;

        const double y =
            (N + h) * cosLat * sinLon;

        const double z =
            (N * (1.0 - WGS84_E2) + h)
                * sinLat;

        return Vector3(x, y, z);
    }


    Vector3 CoordinateTransform::ecefToENU(
        const Vector3& satellitePosition,
        const GeodeticCoordinate& observer
    )
    {
        // 관측자의 ECEF 위치
        const Vector3 observerPosition =
            geodeticToECEF(observer);

        // 위성의 상대 위치 벡터
        const Vector3 delta =
            satellitePosition - observerPosition;

        // 위도 및 경도를 라디안으로 변환
        const double lat =
            observer.latitude * constants::DEG_TO_RAD;

        const double lon =
            observer.longitude * constants::DEG_TO_RAD;

        const double sinLat = std::sin(lat);
        const double cosLat = std::cos(lat);

        const double sinLon = std::sin(lon);
        const double cosLon = std::cos(lon);

        const double dx = delta.getX();
        const double dy = delta.getY();
        const double dz = delta.getZ();

        // East
        const double east =
            -sinLon * dx
            + cosLon * dy;

        // North
        const double north =
            -sinLat * cosLon * dx
            -sinLat * sinLon * dy
            + cosLat * dz;

        // Up
        const double up =
            cosLat * cosLon * dx
            + cosLat * sinLon * dy
            + sinLat * dz;

        return Vector3(east, north, up);
    }

    TopocentricCoordinate
    CoordinateTransform::enuToTopocentric(
        const Vector3& enu
    )
    {
        const double east = enu.getX();
        const double north = enu.getY();
        const double up = enu.getZ();

        const double range = enu.magnitude();

        if (!std::isfinite(range) || range <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid observation range"
            );
        }

        // 수평 방향 거리
        const double horizontal =
            std::hypot(east, north);

        // 천정과 천저에서는 방위각이 정의되지 않음
        const bool azimuthDefined =
            horizontal > range * 1e-12;

        double azimuth = 0.0;

        if (azimuthDefined)
        {
            azimuth = std::atan2(east, north)
                * constants::RAD_TO_DEG;

            // 0 ~ 360도 범위로 변환
            if (azimuth < 0.0)
            {
                azimuth += 360.0;
            }
        }

        const double elevation =
            std::atan2(up, horizontal)
            * constants::RAD_TO_DEG;

        return TopocentricCoordinate{
            azimuth,
            elevation,
            range,
            azimuthDefined
        };
    }

    TopocentricCoordinate
    CoordinateTransform::ecefToTopocentric(
        const Vector3& satellitePosition,
        const GeodeticCoordinate& observer
    )
    {
        const auto enu = ecefToENU(
            satellitePosition,
            observer
        );

        return enuToTopocentric(enu);
    }

}
