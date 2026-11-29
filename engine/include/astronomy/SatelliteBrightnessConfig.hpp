#pragma once

#include <cmath>
#include <stdexcept>

namespace orbit
{
    struct SatelliteBrightnessConfig
    {
        // 1 AU에서 태양의 겉보기 V 등급
        double solarApparentMagnitude{-26.74};

        // 천문 단위 (km)
        static constexpr double AU_KM = 149597870.7;

        // 대기 소광 적용 여부
        bool applyAtmosphericExtinction{true};

        // 대기 소광 계수 (mag / airmass)
        double extinctionCoefficient{0.2};

        // 밝기 기반 방해 후보 판정 기준 등급
        //
        // 등급이 작을수록 밝은 천체이다.
        // 실제 망원경의 검출 한계와는 구분한다.
        double limitingMagnitude{8.0};

        // 위성의 최소 관측 고도각 (degrees)
        double minimumSatelliteAltitudeDeg{0.0};

        // 관측 환경의 최대 태양 고도각 (degrees)
        double maximumSolarAltitudeDeg{-18.0};

        // 어두운 관측 환경 조건 적용 여부
        bool requireDarkSky{true};

        // 모든 설정값의 유효성 검사
        void validate() const
        {
            if (!std::isfinite(solarApparentMagnitude))
            {
                throw std::invalid_argument(
                    "Solar magnitude must be finite."
                );
            }

            if (
                !std::isfinite(extinctionCoefficient) ||
                extinctionCoefficient < 0.0
            )
            {
                throw std::invalid_argument(
                    "Extinction coefficient must be "
                    "finite and non-negative."
                );
            }

            if (!std::isfinite(limitingMagnitude))
            {
                throw std::invalid_argument(
                    "Limiting magnitude must be finite."
                );
            }

            if (
                !std::isfinite(minimumSatelliteAltitudeDeg) ||
                minimumSatelliteAltitudeDeg < 0.0 ||
                minimumSatelliteAltitudeDeg > 90.0
            )
            {
                throw std::invalid_argument(
                    "Minimum satellite altitude must "
                    "be between 0 and 90 degrees."
                );
            }

            if (
                !std::isfinite(maximumSolarAltitudeDeg) ||
                maximumSolarAltitudeDeg < -90.0 ||
                maximumSolarAltitudeDeg > 90.0
            )
            {
                throw std::invalid_argument(
                    "Maximum solar altitude must "
                    "be between -90 and 90 degrees."
                );
            }
        }
    };
}