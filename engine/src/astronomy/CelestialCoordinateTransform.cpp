#include "astronomy/CelestialCoordinateTransform.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        constexpr double PI =
            std::numbers::pi_v<double>;

        constexpr double DEG_TO_RAD =
            PI / 180.0;

        constexpr double RAD_TO_DEG =
            180.0 / PI;

        constexpr double J2000_JD =
            2451545.0;

        constexpr double DAYS_PER_CENTURY =
            36525.0;

        constexpr double DIRECTION_EPSILON =
            1.0e-14;

        double toRadians(double degrees)
        {
            return degrees * DEG_TO_RAD;
        }

        double toDegrees(double radians)
        {
            return radians * RAD_TO_DEG;
        }
    }

    // ====================================
    // 1. 입력 검증
    // ====================================

    void CelestialCoordinateTransform::validateLatitude(
        double latitudeDeg
    )
    {
        if (!std::isfinite(latitudeDeg) ||
            latitudeDeg < -90.0 ||
            latitudeDeg > 90.0)
        {
            throw std::invalid_argument(
                "Invalid observer latitude"
            );
        }
    }

    void CelestialCoordinateTransform::validateLongitude(
        double longitudeDeg
    )
    {
        if (!std::isfinite(longitudeDeg) ||
            longitudeDeg < -180.0 ||
            longitudeDeg > 180.0)
        {
            throw std::invalid_argument(
                "Invalid observer longitude"
            );
        }
    }

    void CelestialCoordinateTransform::validateEquatorial(
        const EquatorialCoordinates& coordinates
    )
    {
        if (!std::isfinite(
                coordinates.rightAscensionDeg
            ) ||
            !std::isfinite(
                coordinates.declinationDeg
            ) ||
            coordinates.declinationDeg < -90.0 ||
            coordinates.declinationDeg > 90.0)
        {
            throw std::invalid_argument(
                "Invalid equatorial coordinates"
            );
        }

        if (!coordinates.rightAscensionDefined &&
            std::abs(std::cos(toRadians(
                coordinates.declinationDeg
            ))) > DIRECTION_EPSILON)
        {
            throw std::invalid_argument(
                "Undefined right ascension outside pole"
            );
        }
    }

    void CelestialCoordinateTransform::validateHorizontal(
        const HorizontalCoordinates& coordinates
    )
    {
        if (!std::isfinite(
                coordinates.azimuthDeg
            ) ||
            !std::isfinite(
                coordinates.altitudeDeg
            ) ||
            coordinates.altitudeDeg < -90.0 ||
            coordinates.altitudeDeg > 90.0)
        {
            throw std::invalid_argument(
                "Invalid horizontal coordinates"
            );
        }

        if (!coordinates.azimuthDefined &&
            std::abs(std::cos(toRadians(
                coordinates.altitudeDeg
            ))) > DIRECTION_EPSILON)
        {
            throw std::invalid_argument(
                "Undefined azimuth outside zenith or nadir"
            );
        }
    }

    // ====================================
    // 2. 단위 방향 벡터 생성
    // ====================================

    Vector3 CelestialCoordinateTransform::unitDirection(
        const Vector3& direction
    )
    {
        const double x = direction.getX();
        const double y = direction.getY();
        const double z = direction.getZ();

        if (!std::isfinite(x) ||
            !std::isfinite(y) ||
            !std::isfinite(z))
        {
            throw std::invalid_argument(
                "Non-finite direction vector"
            );
        }

        // 먼저 크기를 조정하여 큰 벡터에서
        // norm 계산 시 Overflow를 방지.
        const double scale = std::max({
            std::abs(x),
            std::abs(y),
            std::abs(z)
        });

        if (scale == 0.0)
        {
            throw std::invalid_argument(
                "Zero direction vector"
            );
        }

        const double sx = x / scale;
        const double sy = y / scale;
        const double sz = z / scale;

        const double norm =
            std::hypot(sx, sy, sz);

        return Vector3(
            sx / norm,
            sy / norm,
            sz / norm
        );
    }

    // ====================================
    // 3. 각도 정규화
    // ====================================

    double CelestialCoordinateTransform::normalizeDegrees(
        double degrees
    )
    {
        if (!std::isfinite(degrees))
        {
            throw std::invalid_argument(
                "Non-finite angle"
            );
        }

        double value =
            std::fmod(degrees, 360.0);

        if (value < 0.0)
        {
            value += 360.0;
        }

        if (value >= 360.0 || value == 0.0)
        {
            return 0.0;
        }

        return value;
    }

    double
    CelestialCoordinateTransform::normalizeSignedDegrees(
        double degrees
    )
    {
        const double value =
            normalizeDegrees(degrees);

        return value >= 180.0
            ? value - 360.0
            : value;
    }

    double CelestialCoordinateTransform::hoursToDegrees(
        double hours
    )
    {
        if (!std::isfinite(hours))
        {
            throw std::invalid_argument(
                "Non-finite hour angle"
            );
        }

        return normalizeDegrees(
            std::fmod(hours, 24.0) * 15.0
        );
    }

    double CelestialCoordinateTransform::degreesToHours(
        double degrees
    )
    {
        return normalizeDegrees(degrees) / 15.0;
    }

    // ====================================
    // 4. Greenwich Mean Sidereal Time
    // ====================================

    double
    CelestialCoordinateTransform::greenwichMeanSiderealTime(
        const TimeUtils::TimePoint& time
    )
    {
        // 기존 Julian Date 변환 함수 재사용.
        // UTC를 UT1으로 근사.
        const double jd =
            TimeUtils::toJulianDate(time);

        if (!std::isfinite(jd))
        {
            throw std::invalid_argument(
                "Invalid Julian date"
            );
        }

        const double days =
            jd - J2000_JD;

        const double centuries =
            days / DAYS_PER_CENTURY;

        // 고전적인 GMST 근사 다항식.
        const double gmst =
            280.46061837 +
            360.98564736629 * days +
            0.000387933 *
                centuries * centuries -
            centuries * centuries * centuries /
                38710000.0;

        return normalizeDegrees(gmst);
    }

    // ====================================
    // 5. Local Sidereal Time
    // ====================================

    SiderealTime
    CelestialCoordinateTransform::calculateSiderealTime(
        const TimeUtils::TimePoint& time,
        double longitudeDeg
    )
    {
        validateLongitude(longitudeDeg);

        const double gmst =
            greenwichMeanSiderealTime(time);

        const double lst =
            normalizeDegrees(
                gmst + longitudeDeg
            );

        return {gmst, lst};
    }

    // ====================================
    // 6. Hour Angle
    // ====================================

    double CelestialCoordinateTransform::hourAngle(
        double localSiderealDeg,
        double rightAscensionDeg
    )
    {
        return normalizeSignedDegrees(
            normalizeDegrees(localSiderealDeg) -
            normalizeDegrees(rightAscensionDeg)
        );
    }

    // ====================================
    // 7. Equatorial -> Cartesian
    // ====================================

    Vector3
    CelestialCoordinateTransform::equatorialToUnitVector(
        const EquatorialCoordinates& coordinates
    )
    {
        validateEquatorial(coordinates);

        // 천구 극점에서는 적경과 무관한 방향.
        if (std::abs(coordinates.declinationDeg) == 90.0)
        {
            return Vector3(
                0.0,
                0.0,
                coordinates.declinationDeg > 0.0
                    ? 1.0 : -1.0
            );
        }

        const double ra = toRadians(
            normalizeDegrees(
                coordinates.rightAscensionDeg
            )
        );

        const double dec =
            toRadians(coordinates.declinationDeg);

        const double cosDec = std::cos(dec);

        return Vector3(
            cosDec * std::cos(ra),
            cosDec * std::sin(ra),
            std::sin(dec)
        );
    }

    // ====================================
    // 8. Cartesian -> Equatorial
    // ====================================

    EquatorialCoordinates
    CelestialCoordinateTransform::unitVectorToEquatorial(
        const Vector3& direction
    )
    {
        const Vector3 v =
            unitDirection(direction);

        const double horizontal =
            std::hypot(
                v.getX(),
                v.getY()
            );

        const double dec =
            toDegrees(std::atan2(
                v.getZ(),
                horizontal
            ));

        // 극점에서는 적경이 정의되지 않음.
        if (horizontal <= DIRECTION_EPSILON)
        {
            return {
                0.0,
                dec,
                false
            };
        }

        const double ra =
            normalizeDegrees(
                toDegrees(std::atan2(
                    v.getY(),
                    v.getX()
                ))
            );

        return {ra, dec, true};
    }

    // ====================================
    // 9. Horizontal -> ENU
    // ====================================

    Vector3 CelestialCoordinateTransform::horizontalToENU(
        const HorizontalCoordinates& coordinates
    )
    {
        validateHorizontal(coordinates);

        // 천정 또는 천저.
        if (std::abs(coordinates.altitudeDeg) == 90.0)
        {
            return Vector3(
                0.0,
                0.0,
                coordinates.altitudeDeg > 0.0
                    ? 1.0 : -1.0
            );
        }

        const double az = toRadians(
            normalizeDegrees(
                coordinates.azimuthDeg
            )
        );

        const double alt =
            toRadians(coordinates.altitudeDeg);

        const double cosAlt =
            std::cos(alt);

        // Vector3의 X, Y, Z에 각각
        // East, North, Up 성분을 저장.
        return Vector3(
            cosAlt * std::sin(az),
            cosAlt * std::cos(az),
            std::sin(alt)
        );
    }

    // ====================================
    // 10. ENU -> Horizontal
    // ====================================

    HorizontalCoordinates
    CelestialCoordinateTransform::enuToHorizontal(
        const Vector3& direction
    )
    {
        const Vector3 v =
            unitDirection(direction);

        const double east = v.getX();
        const double north = v.getY();
        const double up = v.getZ();

        const double horizontal =
            std::hypot(east, north);

        const double altitude =
            toDegrees(std::atan2(
                up,
                horizontal
            ));

        if (horizontal <= DIRECTION_EPSILON)
        {
            return {
                0.0,
                altitude,
                false
            };
        }

        const double azimuth =
            normalizeDegrees(
                toDegrees(
                    std::atan2(east, north)
                )
            );

        return {
            azimuth,
            altitude,
            true
        };
    }

    // ====================================
    // 11. Equatorial -> Horizontal
    //     Local Sidereal Time 기반
    // ====================================

    HorizontalCoordinates
    CelestialCoordinateTransform
        ::equatorialToHorizontalAtLST(
            const EquatorialCoordinates& coordinates,
            double latitudeDeg,
            double localSiderealDeg
        )
    {
        validateLatitude(latitudeDeg);

        const Vector3 direction =
            equatorialToUnitVector(coordinates);

        const double phi =
            toRadians(latitudeDeg);

        const double lst =
            toRadians(
                normalizeDegrees(localSiderealDeg)
            );

        const double cosPhi = std::cos(phi);
        const double sinPhi = std::sin(phi);

        const double cosLST = std::cos(lst);
        const double sinLST = std::sin(lst);

        const double x = direction.getX();
        const double y = direction.getY();
        const double z = direction.getZ();

        // cos(dec) * cos(hour angle)
        const double meridian =
            cosLST * x + sinLST * y;

        // East, North, Up 방향 성분.
        const double east =
            -sinLST * x + cosLST * y;

        const double north =
            -sinPhi * meridian +
            cosPhi * z;

        const double up =
            cosPhi * meridian +
            sinPhi * z;

        return enuToHorizontal(
            Vector3(east, north, up)
        );
    }

    // ====================================
    // 12. Horizontal -> Equatorial
    //     Local Sidereal Time 기반
    // ====================================

    EquatorialCoordinates
    CelestialCoordinateTransform
        ::horizontalToEquatorialAtLST(
            const HorizontalCoordinates& coordinates,
            double latitudeDeg,
            double localSiderealDeg
        )
    {
        validateLatitude(latitudeDeg);

        const Vector3 enu =
            horizontalToENU(coordinates);

        const double phi =
            toRadians(latitudeDeg);

        const double lst =
            toRadians(
                normalizeDegrees(localSiderealDeg)
            );

        const double cosPhi = std::cos(phi);
        const double sinPhi = std::sin(phi);

        const double cosLST = std::cos(lst);
        const double sinLST = std::sin(lst);

        const double east = enu.getX();
        const double north = enu.getY();
        const double up = enu.getZ();

        // 정방향 변환의 역회전.
        const double meridian =
            cosPhi * up -
            sinPhi * north;

        const double z =
            sinPhi * up +
            cosPhi * north;

        const double x =
            cosLST * meridian -
            sinLST * east;

        const double y =
            sinLST * meridian +
            cosLST * east;

        return unitVectorToEquatorial(
            Vector3(x, y, z)
        );
    }

    // ====================================
    // 13. UTC 기반 정방향 변환
    // ====================================

    HorizontalCoordinates
    CelestialCoordinateTransform::equatorialToHorizontal(
        const EquatorialCoordinates& coordinates,
        double latitudeDeg,
        double longitudeDeg,
        const TimeUtils::TimePoint& time
    )
    {
        const SiderealTime sidereal =
            calculateSiderealTime(
                time,
                longitudeDeg
            );

        return equatorialToHorizontalAtLST(
            coordinates,
            latitudeDeg,
            sidereal.localMeanDeg
        );
    }

    // ====================================
    // 14. UTC 기반 역방향 변환
    // ====================================

    EquatorialCoordinates
    CelestialCoordinateTransform::horizontalToEquatorial(
        const HorizontalCoordinates& coordinates,
        double latitudeDeg,
        double longitudeDeg,
        const TimeUtils::TimePoint& time
    )
    {
        const SiderealTime sidereal =
            calculateSiderealTime(
                time,
                longitudeDeg
            );

        return horizontalToEquatorialAtLST(
            coordinates,
            latitudeDeg,
            sidereal.localMeanDeg
        );
    }

    // ====================================
    // 15. 방향 벡터 사이의 각거리
    // ====================================

    double
    CelestialCoordinateTransform::angularSeparationDeg(
        const Vector3& first,
        const Vector3& second
    )
    {
        const Vector3 a =
            unitDirection(first);

        const Vector3 b =
            unitDirection(second);

        const double ax = a.getX();
        const double ay = a.getY();
        const double az = a.getZ();

        const double bx = b.getX();
        const double by = b.getY();
        const double bz = b.getZ();

        // 내적
        const double dot =
            ax * bx +
            ay * by +
            az * bz;

        // 외적
        const double cx =
            ay * bz - az * by;

        const double cy =
            az * bx - ax * bz;

        const double cz =
            ax * by - ay * bx;

        const double crossMagnitude =
            std::hypot(cx, cy, cz);

        // acos(dot)보다 매우 작은 각도에서
        // 수치적으로 안정적인 방식.
        return toDegrees(
            std::atan2(
                crossMagnitude,
                dot
            )
        );
    }

    // ====================================
    // 16. 적도 좌표 사이의 각거리
    // ====================================

    double
    CelestialCoordinateTransform::angularSeparationDeg(
        const EquatorialCoordinates& first,
        const EquatorialCoordinates& second
    )
    {
        return angularSeparationDeg(
            equatorialToUnitVector(first),
            equatorialToUnitVector(second)
        );
    }

    // ====================================
    // 17. 지평 좌표 사이의 각거리
    // ====================================

    double
    CelestialCoordinateTransform::angularSeparationDeg(
        const HorizontalCoordinates& first,
        const HorizontalCoordinates& second
    )
    {
        return angularSeparationDeg(
            horizontalToENU(first),
            horizontalToENU(second)
        );
    }
}