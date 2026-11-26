
#include "astronomy/SolarPositionCalculator.hpp"

#include "core/Constants.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace orbit
{
    namespace
    {
        // Astronomical Unit (km)
        constexpr double AU_KM =
            149597870.7;

        // J2000 Julian Date
        constexpr double J2000 =
            2451545.0;
    }

    // 각도 정규화
    double SolarPositionCalculator::normalizeDegrees(
        double angle
    )
    {
        double result =
            std::fmod(angle, 360.0);

        if (result < 0.0)
        {
            result += 360.0;
        }

        return result;
    }

    // 지구 중심 태양 위치 계산
    SolarPosition SolarPositionCalculator::calculate(
        const TimeUtils::TimePoint& time
    )
    {
        // Julian Date
        const double jd =
            TimeUtils::toJulianDate(time);

        // J2000 이후 경과 일수
        const double d = jd - J2000;

        // Mean Anomaly (degrees)
        const double g =
            normalizeDegrees(
                357.529
                + 0.98560028 * d
            );

        // Mean Longitude (degrees)
        const double q =
            normalizeDegrees(
                280.459
                + 0.98564736 * d
            );

        // Mean Anomaly -> radians
        const double gRad =
            g * constants::DEG_TO_RAD;

        // Ecliptic Longitude (degrees)
        const double longitude =
            normalizeDegrees(
                q
                + 1.915 * std::sin(gRad)
                + 0.020 * std::sin(2.0 * gRad)
            );

        // Obliquity of the Ecliptic
        const double obliquity =
            23.439
            - 0.00000036 * d;

        // Convert to radians
        const double longitudeRad =
            longitude * constants::DEG_TO_RAD;

        const double obliquityRad =
            obliquity * constants::DEG_TO_RAD;

        // Earth-Sun distance (AU)
        const double distanceAU =
            1.00014
            - 0.01671 * std::cos(gRad)
            - 0.00014 * std::cos(2.0 * gRad);

        // AU -> km
        const double distanceKm =
            distanceAU * AU_KM;

        // 태양의 근사 적도 좌표
        const double x =
            distanceKm
            * std::cos(longitudeRad);

        const double y =
            distanceKm
            * std::cos(obliquityRad)
            * std::sin(longitudeRad);

        const double z =
            distanceKm
            * std::sin(obliquityRad)
            * std::sin(longitudeRad);

        // Right Ascension
        const double rightAscension =
            normalizeDegrees(
                std::atan2(y, x)
                * constants::RAD_TO_DEG
            );

        // Declination
        const double declination =
            std::asin(
                std::clamp(
                    z / distanceKm,
                    -1.0,
                    1.0
                )
            ) * constants::RAD_TO_DEG;

        SolarPosition result;

        result.equatorialPosition =
            Vector3(x, y, z);

        result.distanceAU = distanceAU;
        result.distanceKm = distanceKm;

        result.rightAscension =
            rightAscension;

        result.declination =
            declination;

        result.timestamp = time;

        return result;
    }

    // 근사 적도 좌표 -> 근사 ECEF
    Vector3 SolarPositionCalculator::toECEF(
        const SolarPosition& sun
    )
    {
        const double gmst =
            CoordinateTransform::calculateGMST(
                sun.timestamp
            );

        // 기존 회전 행렬 재사용
        return CoordinateTransform::rotateZ(
            sun.equatorialPosition,
            gmst
        );
    }

    // 관측자 기준 태양 위치 계산
    SolarObservation SolarPositionCalculator::observe(
        const SolarPosition& sun,
        const GeodeticCoordinate& observer
    )
    {
        // 태양의 근사 ECEF 좌표
        const auto sunECEF =
            toECEF(sun);

        // ECEF -> 관측자 기준 좌표
        const auto topocentric =
            CoordinateTransform::ecefToTopocentric(
                sunECEF,
                observer
            );

        SolarObservation result;

        result.azimuth =
            topocentric.azimuth;

        result.elevation =
            topocentric.elevation;

        result.range =
            topocentric.range;

        result.azimuthDefined =
            topocentric.azimuthDefined;

        result.twilight =
            classifyTwilight(
                result.elevation
            );

        return result;
    }

    // 박명 상태 분류
    TwilightType
    SolarPositionCalculator::classifyTwilight(
        double solarElevation
    )
    {
        if (!std::isfinite(solarElevation) ||
            solarElevation < -90.0 ||
            solarElevation > 90.0)
        {
            throw std::invalid_argument(
                "Invalid solar elevation"
            );
        }

        if (solarElevation >= 0.0)
        {
            return TwilightType::Daylight;
        }

        if (solarElevation > -6.0)
        {
            return TwilightType::Civil;
        }

        if (solarElevation > -12.0)
        {
            return TwilightType::Nautical;
        }

        if (solarElevation > -18.0)
        {
            return TwilightType::Astronomical;
        }

        return TwilightType::Night;
    }

    // 박명 상태 문자열 변환
    std::string
    SolarPositionCalculator::twilightToString(
        TwilightType type
    )
    {
        switch (type)
        {
        case TwilightType::Daylight:
            return "Daylight";

        case TwilightType::Civil:
            return "Civil Twilight";

        case TwilightType::Nautical:
            return "Nautical Twilight";

        case TwilightType::Astronomical:
            return "Astronomical Twilight";

        case TwilightType::Night:
            return "Night";

        default:
            throw std::invalid_argument(
                "Unknown twilight type"
            );
        }
    }
}
