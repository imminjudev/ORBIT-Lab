#include "astronomy/PrecessionCalculator.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        constexpr double ARCSEC_TO_RAD =
            std::numbers::pi_v<double> /
            (180.0 * 3600.0);

        using Transform =
            CelestialCoordinateTransform;

        // Z축을 중심으로 능동 회전.
        Vector3 rotateZ(
            const Vector3& v,
            double angle
        )
        {
            const double c = std::cos(angle);
            const double s = std::sin(angle);

            return Vector3(
                c * v.getX() - s * v.getY(),
                s * v.getX() + c * v.getY(),
                v.getZ()
            );
        }

        // Y축을 중심으로 능동 회전.
        Vector3 rotateY(
            const Vector3& v,
            double angle
        )
        {
            const double c = std::cos(angle);
            const double s = std::sin(angle);

            return Vector3(
                c * v.getX() + s * v.getZ(),
                v.getY(),
                -s * v.getX() + c * v.getZ()
            );
        }
    }

    // ====================================
    // 1. IAU 1976 세차각 계산
    // ====================================

    PrecessionAngles
    PrecessionCalculator::calculateAngles(
        double julianDate
    )
    {
        if (!std::isfinite(julianDate))
        {
            throw std::invalid_argument(
                "Invalid Julian date"
            );
        }

        const double t =
            (julianDate - J2000_JD) / 36525.0;

        // 프로젝트 적용 범위:
        // J2000 기준 앞뒤 100 Julian years.
        if (std::abs(t) > 1.0)
        {
            throw std::out_of_range(
                "Date outside supported precession range"
            );
        }

        const double t2 = t * t;
        const double t3 = t2 * t;

        return {
            2306.2181 * t +
            0.30188 * t2 +
            0.017998 * t3,

            2306.2181 * t +
            1.09468 * t2 +
            0.018203 * t3,

            2004.3109 * t -
            0.42665 * t2 -
            0.041833 * t3
        };
    }

    // ====================================
    // 2. J2000 -> Mean of Date
    // ====================================

    EquatorialCoordinates
    PrecessionCalculator::j2000ToDate(
        const EquatorialCoordinates& coordinates,
        double julianDate
    )
    {
        const auto angles =
            calculateAngles(julianDate);

        const auto v =
            Transform::equatorialToUnitVector(
                coordinates
            );

        const double zeta =
            angles.zetaArcsec * ARCSEC_TO_RAD;

        const double z =
            angles.zArcsec * ARCSEC_TO_RAD;

        const double theta =
            angles.thetaArcsec * ARCSEC_TO_RAD;

        // 회전 순서:
        // Rz(z) * Ry(-theta) * Rz(zeta)

        const auto first =
            rotateZ(v, zeta);

        const auto second =
            rotateY(first, -theta);

        const auto third =
            rotateZ(second, z);

        return Transform::unitVectorToEquatorial(
            third
        );
    }

    // ====================================
    // 3. Mean of Date -> J2000
    // ====================================

    EquatorialCoordinates
    PrecessionCalculator::dateToJ2000(
        const EquatorialCoordinates& coordinates,
        double julianDate
    )
    {
        const auto angles =
            calculateAngles(julianDate);

        const auto v =
            Transform::equatorialToUnitVector(
                coordinates
            );

        const double zeta =
            angles.zetaArcsec * ARCSEC_TO_RAD;

        const double z =
            angles.zArcsec * ARCSEC_TO_RAD;

        const double theta =
            angles.thetaArcsec * ARCSEC_TO_RAD;

        // 정방향 회전의 역순 및 반대 각도.
        const auto first =
            rotateZ(v, -z);

        const auto second =
            rotateY(first, theta);

        const auto third =
            rotateZ(second, -zeta);

        return Transform::unitVectorToEquatorial(
            third
        );
    }

    // ====================================
    // 4. UTC 시각 기반 정방향 변환
    // ====================================

    EquatorialCoordinates
    PrecessionCalculator::j2000ToDate(
        const EquatorialCoordinates& coordinates,
        const TimeUtils::TimePoint& time
    )
    {
        // 세차 모델에서 TT가 필요하지만
        // 현재 엔진에서는 UTC로 근사.
        return j2000ToDate(
            coordinates,
            TimeUtils::toJulianDate(time)
        );
    }

    // ====================================
    // 5. UTC 시각 기반 역방향 변환
    // ====================================

    EquatorialCoordinates
    PrecessionCalculator::dateToJ2000(
        const EquatorialCoordinates& coordinates,
        const TimeUtils::TimePoint& time
    )
    {
        return dateToJ2000(
            coordinates,
            TimeUtils::toJulianDate(time)
        );
    }
}