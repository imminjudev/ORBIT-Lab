#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>

#include "core/TimeUtils.hpp"

namespace orbit
{
    // 관측 스케줄 후보 상태
    enum class ObservationCandidateStatus
    {
        NotEvaluated,
        TargetBelowMinimumAltitude,
        SkyTooBright,
        IncompleteCoverage,
        ExcessiveGeometricInterference,
        ExcessiveBrightInterference,
        ExcessiveUnknownInterference,
        Eligible
    };

    struct ObservationScheduleCandidate
    {
        // 1. 후보 식별 및 순위
        std::size_t candidateIndex{0};
        std::size_t rank{0};

        // 2. 관측 시간
        TimeUtils::TimePoint startTime{};
        TimeUtils::TimePoint endTime{};

        double delaySeconds{0.0};
        double sessionDurationSeconds{0.0};
        double totalExposureSeconds{0.0};

        std::size_t exposureCount{0};

        // 3. 천체 관측 환경
        double minimumTargetAltitudeDeg{90.0};
        double maximumTargetAltitudeDeg{-90.0};
        double averageTargetAltitudeDeg{0.0};

        double minimumSolarAltitudeDeg{90.0};
        double maximumSolarAltitudeDeg{-90.0};

        bool targetVisibilitySatisfied{false};
        bool darkSkySatisfied{false};

        // 4. 기하학적 방해
        double geometricOverlapSeconds{0.0};

        std::size_t geometricAffectedExposureCount{0};

        bool geometricAnalysisPerformed{false};
        bool geometricCoverageComplete{false};

        // 5. 밝기 기반 방해
        double brightOverlapSeconds{0.0};
        double unknownOverlapSeconds{0.0};

        std::size_t brightAffectedExposureCount{0};

        std::optional<double> brightestMagnitude;

        bool brightnessAnalysisPerformed{false};
        bool brightnessCoverageComplete{false};

        // 6. 목적 함수 구성 요소
        double geometricPenalty{0.0};
        double brightnessPenalty{0.0};
        double altitudePenalty{0.0};
        double delayPenalty{0.0};
        double unknownPenalty{0.0};

        // 비용 최소화 방식: 낮을수록 좋은 후보
        double objectiveCost{
            std::numeric_limits<double>::infinity()
        };

        // 7. 평가 통계
        std::size_t visibilityEvaluations{0};
        std::size_t brightnessEvaluations{0};

        double evaluationMilliseconds{0.0};

        // 8. 모델 품질 및 후보 상태
        bool qualityWarnings{false};

        ObservationCandidateStatus status{
            ObservationCandidateStatus::NotEvaluated
        };

        // 9. 방해 비율
        double getGeometricInterferenceRatio() const noexcept
        {
            return calculateRatio(geometricOverlapSeconds);
        }

        double getBrightInterferenceRatio() const noexcept
        {
            return calculateRatio(brightOverlapSeconds);
        }

        double getUnknownInterferenceRatio() const noexcept
        {
            return calculateRatio(unknownOverlapSeconds);
        }

        double getGeometricInterferencePercentage()
            const noexcept
        {
            return getGeometricInterferenceRatio() * 100.0;
        }

        double getBrightInterferencePercentage()
            const noexcept
        {
            return getBrightInterferenceRatio() * 100.0;
        }

        double getUnknownInterferencePercentage()
            const noexcept
        {
            return getUnknownInterferenceRatio() * 100.0;
        }

        // 10. 후보 평가 여부
        bool isEvaluated() const noexcept
        {
            return status !=
                ObservationCandidateStatus::NotEvaluated;
        }

        bool isEligible() const noexcept
        {
            return status ==
                ObservationCandidateStatus::Eligible;
        }

        bool hasFiniteCost() const noexcept
        {
            return std::isfinite(objectiveCost);
        }

        // 11. 분석 범위 충족 여부
        bool hasCompleteCoverage() const noexcept
        {
            return
                geometricAnalysisPerformed &&
                geometricCoverageComplete &&
                (
                    !brightnessAnalysisPerformed ||
                    brightnessCoverageComplete
                );
        }

        bool hasQualityWarnings() const noexcept
        {
            return
                qualityWarnings ||
                !hasCompleteCoverage();
        }

        bool hasGeometricInterference() const noexcept
        {
            return geometricAnalysisPerformed &&
                geometricOverlapSeconds > 0.0;
        }

        bool hasBrightInterference() const noexcept
        {
            return brightnessAnalysisPerformed &&
                brightOverlapSeconds > 0.0;
        }

        bool hasUnknownInterference() const noexcept
        {
            return brightnessAnalysisPerformed &&
                unknownOverlapSeconds > 0.0;
        }

        bool isBaseline() const noexcept
        {
            return candidateIndex == 0;
        }

    private:
        double calculateRatio(
            double overlapSeconds
        ) const noexcept
        {
            if (totalExposureSeconds <= 0.0)
            {
                return 0.0;
            }

            return std::clamp(
                overlapSeconds / totalExposureSeconds,
                0.0,
                1.0
            );
        }
    };
}