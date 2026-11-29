#pragma once

#include <cmath>
#include <cstddef>
#include <stdexcept>

#include "astronomy/FOVCrossingConfig.hpp"
#include "astronomy/BrightnessInterferenceConfig.hpp"

namespace orbit
{
    // 최적화 목적 함수
    enum class ObservationOptimizationObjective
    {
        MinimizeGeometricInterference,
        MinimizeBrightInterference,
        Balanced
    };

    // 최적화 알고리즘 종류
    enum class ObservationOptimizationStrategy
    {
        ExhaustiveSearch,
        GreedySearch
    };

    struct ObservationOptimizationConfig
    {
        // 1. 최적화 방식
        ObservationOptimizationObjective objective{
            ObservationOptimizationObjective::Balanced
        };

        ObservationOptimizationStrategy strategy{
            ObservationOptimizationStrategy::ExhaustiveSearch
        };

        // 2. 노출 시작 시각 탐색 간격 (seconds)
        double searchStepSeconds{10.0};

        // 관측 환경 평가 간격 (seconds)
        double visibilityStepSeconds{10.0};

        // 3. 최대 후보 스케줄 수
        std::size_t maxCandidates{10000};

        // 최대 관측 환경 평가 횟수
        std::size_t maxVisibilityEvaluations{2000000};

        // 4. 관측 환경 제약 조건
        double minimumTargetAltitudeDeg{20.0};

        double maximumSolarAltitudeDeg{-18.0};

        bool requireDarkSky{true};

        // 5. 불완전한 분석 결과 허용 여부
        bool requireCompleteCoverage{true};

        // 6. 최대 허용 방해 비율 (0~1)
        double maximumGeometricInterferenceRatio{1.0};

        double maximumBrightInterferenceRatio{1.0};

        double maximumUnknownInterferenceRatio{0.0};

        // 7. 목적 함수 가중치
        double geometricInterferenceWeight{0.3};

        double brightInterferenceWeight{0.5};

        double targetAltitudeWeight{0.1};

        double delayWeight{0.1};

        // 미확인 구간에 대한 추가 패널티
        double unknownInterferencePenalty{1.0};

        // 8. 기존 분석 엔진 설정
        FOVCrossingConfig crossingConfig;

        BrightnessInterferenceConfig brightnessConfig;

        // 9. 점수가 동일할 때 사용하는 허용 오차
        double scoreTolerance{1.0e-10};

        // 전체 목적 함수 가중치
        double getTotalWeight() const noexcept
        {
            return
                geometricInterferenceWeight +
                brightInterferenceWeight +
                targetAltitudeWeight +
                delayWeight;
        }

        bool usesBrightnessAnalysis() const noexcept
        {
            return objective !=
                ObservationOptimizationObjective::
                    MinimizeGeometricInterference;
        }

        // 10. 설정값 검증
        void validate() const
        {
            validateObjective();
            validateStrategy();

            validatePositive(
                searchStepSeconds,
                "Invalid search step."
            );

            validatePositive(
                visibilityStepSeconds,
                "Invalid visibility step."
            );

            if (maxCandidates == 0 ||
                maxVisibilityEvaluations == 0)
            {
                throw std::invalid_argument(
                    "Evaluation budgets must be positive."
                );
            }

            if (
                !std::isfinite(minimumTargetAltitudeDeg) ||
                minimumTargetAltitudeDeg < 0.0 ||
                minimumTargetAltitudeDeg > 90.0
            )
            {
                throw std::invalid_argument(
                    "Invalid minimum target altitude."
                );
            }

            if (
                !std::isfinite(maximumSolarAltitudeDeg) ||
                maximumSolarAltitudeDeg < -90.0 ||
                maximumSolarAltitudeDeg > 90.0
            )
            {
                throw std::invalid_argument(
                    "Invalid maximum solar altitude."
                );
            }

            validateRatio(
                maximumGeometricInterferenceRatio,
                "Invalid geometric interference ratio."
            );

            validateRatio(
                maximumBrightInterferenceRatio,
                "Invalid bright interference ratio."
            );

            validateRatio(
                maximumUnknownInterferenceRatio,
                "Invalid unknown interference ratio."
            );

            validateRatio(
                geometricInterferenceWeight,
                "Invalid geometric interference weight."
            );

            validateRatio(
                brightInterferenceWeight,
                "Invalid bright interference weight."
            );

            validateRatio(
                targetAltitudeWeight,
                "Invalid target altitude weight."
            );

            validateRatio(
                delayWeight,
                "Invalid delay weight."
            );

            if (
                objective ==
                    ObservationOptimizationObjective::Balanced &&
                getTotalWeight() <= 0.0
            )
            {
                throw std::invalid_argument(
                    "Balanced objective requires positive weights."
                );
            }

            validateRatio(
                unknownInterferencePenalty,
                "Invalid unknown interference penalty."
            );

            validateRatio(
                scoreTolerance,
                "Invalid score tolerance."
            );

            crossingConfig.validate();
            brightnessConfig.validate();
        }

    private:
        static void validatePositive(
            double value,
            const char* message
        )
        {
            if (!std::isfinite(value) || value <= 0.0)
            {
                throw std::invalid_argument(message);
            }
        }

        static void validateRatio(
            double value,
            const char* message
        )
        {
            if (
                !std::isfinite(value) ||
                value < 0.0 ||
                value > 1.0
            )
            {
                throw std::invalid_argument(message);
            }
        }

        void validateObjective() const
        {
            switch (objective)
            {
            case ObservationOptimizationObjective::
                MinimizeGeometricInterference:

            case ObservationOptimizationObjective::
                MinimizeBrightInterference:

            case ObservationOptimizationObjective::
                Balanced:
                return;
            }

            throw std::invalid_argument(
                "Invalid optimization objective."
            );
        }

        void validateStrategy() const
        {
            switch (strategy)
            {
            case ObservationOptimizationStrategy::
                ExhaustiveSearch:

            case ObservationOptimizationStrategy::
                GreedySearch:
                return;
            }

            throw std::invalid_argument(
                "Invalid optimization strategy."
            );
        }
    };
}