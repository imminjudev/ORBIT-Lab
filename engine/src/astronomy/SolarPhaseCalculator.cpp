#include "astronomy/SolarPhaseCalculator.hpp"
#include "astronomy/SolarPositionCalculator.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    // 1. 각도 단위 변환
    double SolarPhaseCalculator::degreesToRadians(
        double degrees
    ) noexcept
    {
        return degrees *
            (std::numbers::pi_v<double> / 180.0);
    }

    double SolarPhaseCalculator::radiansToDegrees(
        double radians
    ) noexcept
    {
        return radians *
            (180.0 / std::numbers::pi_v<double>);
    }

    // 2. 위상각 유효성 검사
    void SolarPhaseCalculator::validatePhaseAngle(
        double phaseAngleDeg
    )
    {
        if (
            !std::isfinite(phaseAngleDeg) ||
            phaseAngleDeg < 0.0 ||
            phaseAngleDeg > 180.0
        )
        {
            throw std::invalid_argument(
                "Phase angle must be between "
                "0 and 180 degrees."
            );
        }
    }

    // 3. 방향 벡터 정규화
    Vector3 SolarPhaseCalculator::normalizeDirection(
        const Vector3& direction
    )
    {
        const double x = direction.getX();
        const double y = direction.getY();
        const double z = direction.getZ();

        if (
            !std::isfinite(x) ||
            !std::isfinite(y) ||
            !std::isfinite(z)
        )
        {
            throw std::invalid_argument(
                "Direction vector must be finite."
            );
        }

        // 오버플로 및 언더플로 방지를 위한
        // 최대 절댓값 기반 스케일링
        const double scale = std::max({
            std::abs(x),
            std::abs(y),
            std::abs(z)
        });

        if (scale <= 0.0)
        {
            throw std::invalid_argument(
                "Direction vector must not be zero."
            );
        }

        const double sx = x / scale;
        const double sy = y / scale;
        const double sz = z / scale;

        const double magnitude =
            std::hypot(sx, sy, sz);

        return Vector3(
            sx / magnitude,
            sy / magnitude,
            sz / magnitude
        );
    }

    // 4. 위치 벡터 기반 태양 위상각 계산
    double SolarPhaseCalculator::calculatePhaseAngleDeg(
        const Vector3& satellitePosition,
        const Vector3& sunPosition,
        const Vector3& observerPosition
    )
    {
        // 위성 -> 태양 방향
        const Vector3 sunDirection =
            normalizeDirection(
                sunPosition - satellitePosition
            );

        // 위성 -> 관측자 방향
        const Vector3 observerDirection =
            normalizeDirection(
                observerPosition - satellitePosition
            );

        // 두 단위 벡터의 내적
        const double dot = std::clamp(
            sunDirection.dot(observerDirection),
            -1.0,
            1.0
        );

        // 두 단위 벡터의 외적
        const Vector3 cross =
            sunDirection.cross(observerDirection);

        const double crossMagnitude = std::hypot(
            cross.getX(),
            cross.getY(),
            cross.getZ()
        );

        // acos 대신 atan2를 사용하여
        // 0도 및 180도 부근의 수치 안정성 향상
        const double angleRadians =
            std::atan2(crossMagnitude, dot);

        return std::clamp(
            radiansToDegrees(angleRadians),
            0.0,
            180.0
        );
    }

    // 5. 실제 위성 상태 기반 위상각 계산
    double SolarPhaseCalculator::calculatePhaseAngleDeg(
        const SatelliteState& satellite,
        const Observer& observer
    )
    {
        // 위성 상태와 동일한 시각의 태양 위치 계산
        const auto sun =
            SolarPositionCalculator::calculate(
                satellite.timestamp
            );

        // 위성 TEME -> 근사 ECEF
        const auto earthFixedState =
            CoordinateTransform::temeToECEF(
                satellite
            );

        // 태양 위치 -> 근사 ECEF
        const Vector3 sunPosition =
            SolarPositionCalculator::toECEF(sun);

        // 관측자 ECEF 위치
        const Vector3 observerPosition =
            observer.getECEFPosition();

        return calculatePhaseAngleDeg(
            earthFixedState.position,
            sunPosition,
            observerPosition
        );
    }

    // 6. Lambertian Phase Function
    //
    // Phi(alpha) =
    // [sin(alpha) + (pi - alpha) * cos(alpha)] / pi
    double SolarPhaseCalculator::lambertianPhaseFunction(
        double phaseAngleDeg
    )
    {
        validatePhaseAngle(phaseAngleDeg);

        if (phaseAngleDeg == 0.0)
        {
            return 1.0;
        }

        if (phaseAngleDeg == 180.0)
        {
            return 0.0;
        }

        constexpr double PI =
            std::numbers::pi_v<double>;

        // 180도 부근의 상쇄 오차를 줄이기 위해
        // beta = pi - alpha 사용
        const double beta =
            degreesToRadians(
                180.0 - phaseAngleDeg
            );

        double phase = 0.0;

        if (beta < 0.01)
        {
            // Taylor Series
            //
            // sin(beta) - beta * cos(beta)
            //
            // = beta^3 / 3
            // - beta^5 / 30
            // + beta^7 / 840
            const double beta2 = beta * beta;

            const double beta3 = beta2 * beta;

            phase =
                beta3 *
                (
                    1.0 / 3.0 -
                    beta2 / 30.0 +
                    beta2 * beta2 / 840.0
                ) / PI;
        }
        else
        {
            phase =
                (
                    std::sin(beta) -
                    beta * std::cos(beta)
                ) / PI;
        }

        return std::clamp(
            phase,
            0.0,
            1.0
        );
    }

    // 7. 위상각에 의한 등급 변화량 계산
    //
    // Delta m = -2.5 * log10(Phi)
    double SolarPhaseCalculator::
        calculatePhaseMagnitudeLoss(
            double phaseAngleDeg
        )
    {
        const double phase =
            lambertianPhaseFunction(
                phaseAngleDeg
            );

        // 반사광이 없는 경우 유한한 등급을
        // 계산할 수 없다.
        if (phase <= 0.0)
        {
            return std::numeric_limits<double>
                ::infinity();
        }

        return -2.5 * std::log10(phase);
    }
}