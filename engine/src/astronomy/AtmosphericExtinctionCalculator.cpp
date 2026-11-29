#include "astronomy/AtmosphericExtinctionCalculator.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    // 1. 고도각 유효성 검사
    void AtmosphericExtinctionCalculator::validateAltitude(
        double altitudeDeg
    )
    {
        if (
            !std::isfinite(altitudeDeg) ||
            altitudeDeg < 0.0 ||
            altitudeDeg > 90.0
        )
        {
            throw std::invalid_argument(
                "Altitude must be between 0 and 90 degrees."
            );
        }
    }

    // 2. 대기 소광 계수 검증
    void AtmosphericExtinctionCalculator::validateCoefficient(
        double coefficient
    )
    {
        if (
            !std::isfinite(coefficient) ||
            coefficient < 0.0
        )
        {
            throw std::invalid_argument(
                "Extinction coefficient must be "
                "finite and non-negative."
            );
        }
    }

    // 3. 대기질량 유효성 검사
    void AtmosphericExtinctionCalculator::validateAirMass(
        double airMass
    )
    {
        if (!std::isfinite(airMass) || airMass <= 0.0)
        {
            throw std::invalid_argument(
                "Air mass must be finite and positive."
            );
        }
    }

    // 4. Kasten-Young 대기질량 계산
    //
    // X(h) = 1 / [
    //     sin(h) + 0.50572 * (h + 6.07995)^(-1.6364)
    // ]
    //
    // h: 고도각 (degrees)
    double AtmosphericExtinctionCalculator::calculateAirMass(
        double altitudeDeg
    )
    {
        validateAltitude(altitudeDeg);

        constexpr double DEG_TO_RAD =
            std::numbers::pi_v<double> / 180.0;

        constexpr double MODEL_A = 0.50572;
        constexpr double MODEL_B = 6.07995;
        constexpr double MODEL_C = -1.6364;

        const double altitudeRad =
            altitudeDeg * DEG_TO_RAD;

        const double denominator =
            std::sin(altitudeRad) +
            MODEL_A *
            std::pow(
                altitudeDeg + MODEL_B,
                MODEL_C
            );

        if (
            !std::isfinite(denominator) ||
            denominator <= 0.0
        )
        {
            throw std::runtime_error(
                "Invalid air mass denominator."
            );
        }

        const double airMass = 1.0 / denominator;

        // 천정 부근에서 근사식이 1보다 조금 작은
        // 값을 반환하는 현상을 보정한다.
        return std::max(1.0, airMass);
    }

    // 5. 소광 등급 계산
    //
    // Delta m = k * X
    //
    // k: 대기 소광 계수
    // X: 대기질량
    double AtmosphericExtinctionCalculator::
        calculateExtinctionMagnitude(
            double airMass,
            double coefficient
        )
    {
        validateAirMass(airMass);
        validateCoefficient(coefficient);

        const double extinction =
            coefficient * airMass;

        if (!std::isfinite(extinction))
        {
            throw std::overflow_error(
                "Atmospheric extinction overflow."
            );
        }

        return extinction;
    }

    // 6. 고도각 기반 대기 소광
    double AtmosphericExtinctionCalculator::
        calculateExtinctionAtAltitude(
            double altitudeDeg,
            double coefficient
        )
    {
        const double airMass =
            calculateAirMass(altitudeDeg);

        return calculateExtinctionMagnitude(
            airMass,
            coefficient
        );
    }

    // 7. 대기 투과율 계산
    //
    // T = 10^(-0.4 * Delta m)
    double AtmosphericExtinctionCalculator::
        calculateTransmission(
            double extinctionMagnitude
        )
    {
        if (
            !std::isfinite(extinctionMagnitude) ||
            extinctionMagnitude < 0.0
        )
        {
            throw std::invalid_argument(
                "Extinction magnitude must be "
                "finite and non-negative."
            );
        }

        const double transmission =
            std::pow(
                10.0,
                -0.4 * extinctionMagnitude
            );

        return std::clamp(
            transmission,
            0.0,
            1.0
        );
    }

    // 8. 겉보기 등급에 대기 소광 적용
    //
    // m_observed = m_intrinsic + Delta m
    double AtmosphericExtinctionCalculator::applyExtinction(
        double apparentMagnitude,
        double altitudeDeg,
        double coefficient
    )
    {
        // 반사광이 없는 상태를 나타내는
        // 양의 무한대는 허용한다.
        if (
            std::isnan(apparentMagnitude) ||
            (
                std::isinf(apparentMagnitude) &&
                apparentMagnitude < 0.0
            )
        )
        {
            throw std::invalid_argument(
                "Invalid apparent magnitude."
            );
        }

        const double extinction =
            calculateExtinctionAtAltitude(
                altitudeDeg,
                coefficient
            );

        if (std::isinf(apparentMagnitude))
        {
            return apparentMagnitude;
        }

        const double observedMagnitude =
            apparentMagnitude + extinction;

        if (!std::isfinite(observedMagnitude))
        {
            throw std::overflow_error(
                "Observed magnitude overflow."
            );
        }

        return observedMagnitude;
    }

    // 9. 상대 광속에 대기 소광 적용
    //
    // F_observed = F_intrinsic * T
    double AtmosphericExtinctionCalculator::
        applyExtinctionToFlux(
            double relativeFlux,
            double altitudeDeg,
            double coefficient
        )
    {
        if (
            !std::isfinite(relativeFlux) ||
            relativeFlux < 0.0
        )
        {
            throw std::invalid_argument(
                "Relative flux must be "
                "finite and non-negative."
            );
        }

        const double extinction =
            calculateExtinctionAtAltitude(
                altitudeDeg,
                coefficient
            );

        const double transmission =
            calculateTransmission(extinction);

        return relativeFlux * transmission;
    }
}