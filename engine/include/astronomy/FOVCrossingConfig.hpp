#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace orbit
{
    // 위성의 망원경 시야 통과 탐색 설정
    struct FOVCrossingConfig
    {
        // ====================================
        // 1. 시간 샘플링 설정
        // ====================================

        // 기본 시간 구간의 크기 (seconds)
        double stepSeconds{30.0};

        // 기본 시간 구간을 세분화할 때 사용하는
        // 최대 세부 샘플링 간격 (seconds)
        //
        // 짧은 시야 통과의 검출 가능성을 높인다.
        double maxSubstepSeconds{1.0};

        // ====================================
        // 2. 정밀 탐색 설정
        // ====================================

        // 진입 및 이탈 시각 정밀화 허용 오차
        // 단위: seconds
        double timeToleranceSeconds{0.01};

        // 경계 정밀 탐색의 최대 반복 횟수
        std::size_t maxRefinementIterations{128};

        // ====================================
        // 3. 관측 조건
        // ====================================

        // 위성의 최소 관측 고도 (degrees)
        //
        // 0도로 설정하더라도 위성은
        // 기하학적 지평선 위에 있어야 한다.
        double minimumSatelliteAltitudeDeg{0.0};

        // 천체의 최소 관측 고도 (degrees)
        double minimumTargetAltitudeDeg{20.0};

        // FOV 경계 판정 허용 오차 (degrees)
        //
        // FOVGeometry에서 실제 허용 오차를
        // 시야 크기에 따라 추가로 제한한다.
        double boundaryToleranceDeg{1.0e-10};

        // ====================================
        // 4. 최근접 방향 탐색 설정
        // ====================================

        // 검출된 통과 구간에서 지역 최소
        // 각거리 정밀 탐색 수행 여부
        bool refineClosestApproach{true};

        // ====================================
        // 5. 계산량 제한
        // ====================================

        // 한 번의 분석에서 허용할 최대 평가 횟수
        //
        // 기본 샘플링, 세부 샘플링 및
        // 정밀 탐색 평가를 모두 포함한다.
        std::size_t maxEvaluations{2000000};

        // ====================================
        // 6. 유효 샘플링 간격
        // ====================================

        double getEffectiveStepSeconds()
            const noexcept
        {
            return std::min(
                stepSeconds,
                maxSubstepSeconds
            );
        }

        // ====================================
        // 7. 설정 유효성 검사
        // ====================================

        void validate() const
        {
            validatePositive(
                stepSeconds,
                "Step seconds"
            );

            validatePositive(
                maxSubstepSeconds,
                "Maximum substep seconds"
            );

            validatePositive(
                timeToleranceSeconds,
                "Time tolerance"
            );

            // 정밀 탐색 허용 오차는
            // 실제 샘플링 간격보다 작아야 한다.
            if (
                timeToleranceSeconds >=
                getEffectiveStepSeconds()
            )
            {
                throw std::invalid_argument(
                    "Time tolerance must be smaller "
                    "than the effective sampling step."
                );
            }

            validateAltitude(
                minimumSatelliteAltitudeDeg,
                "Minimum satellite altitude"
            );

            validateAltitude(
                minimumTargetAltitudeDeg,
                "Minimum target altitude"
            );

            if (
                !std::isfinite(boundaryToleranceDeg) ||
                boundaryToleranceDeg < 0.0
            )
            {
                throw std::invalid_argument(
                    "Boundary tolerance must be finite "
                    "and non-negative."
                );
            }

            if (maxRefinementIterations == 0)
            {
                throw std::invalid_argument(
                    "Maximum refinement iterations "
                    "must be greater than zero."
                );
            }

            if (maxEvaluations < 2)
            {
                throw std::invalid_argument(
                    "Maximum evaluations "
                    "must be at least two."
                );
            }
        }

    private:
        // 양수 실수 설정 검증
        static void validatePositive(
            double value,
            const char* fieldName
        )
        {
            if (
                !std::isfinite(value) ||
                value <= 0.0
            )
            {
                throw std::invalid_argument(
                    std::string(fieldName) +
                    " must be finite and positive."
                );
            }
        }

        // 고도각 설정 검증
        static void validateAltitude(
            double altitudeDeg,
            const char* fieldName
        )
        {
            if (
                !std::isfinite(altitudeDeg) ||
                altitudeDeg < 0.0 ||
                altitudeDeg > 90.0
            )
            {
                throw std::invalid_argument(
                    std::string(fieldName) +
                    " must be between "
                    "0 and 90 degrees."
                );
            }
        }
    };
}