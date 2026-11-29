#pragma once

#include <string>
#include <vector>
#include <cstddef>

#include "astronomy/InterferenceInterval.hpp"

namespace orbit
{
    // 특정 시각의 천체 관측 환경
    struct ObservationVisibilitySample
    {
        TimeUtils::TimePoint timestamp{};

        double targetAltitudeDeg{0.0};
        double solarAltitudeDeg{0.0};

        bool targetVisible{false};
        bool darkEnough{false};
        bool requireDarkSky{true};

        bool isEligible() const noexcept
        {
            return targetVisible &&
                (!requireDarkSky || darkEnough);
        }
    };

    // 단일 노출 또는 관측 시간 범위 분석 결과
    struct ObservationVisibilityResult
    {
        std::string targetId;

        TimeUtils::TimePoint startTime{};
        TimeUtils::TimePoint endTime{};

        double minimumTargetAltitudeDeg{90.0};
        double maximumTargetAltitudeDeg{-90.0};
        double averageTargetAltitudeDeg{0.0};

        double minimumSolarAltitudeDeg{90.0};
        double maximumSolarAltitudeDeg{-90.0};

        double analyzedDurationSeconds{0.0};
        double eligibleDurationSeconds{0.0};

        std::size_t evaluations{0};
        std::size_t eligibleEvaluations{0};

        double maximumSampleGapSeconds{0.0};

        bool targetVisibilitySatisfied{false};
        bool darkSkySatisfied{false};
        bool requireDarkSky{true};

        // 샘플링 기반 관측 가능 시간 구간
        std::vector<InterferenceTimeSpan> eligibleWindows;

        bool usedApproximateModel{true};

        double getEligibleRatio() const noexcept
        {
            return analyzedDurationSeconds > 0.0
                ? eligibleDurationSeconds /
                    analyzedDurationSeconds
                : 0.0;
        }

        bool hasEligibleWindows() const noexcept
        {
            return !eligibleWindows.empty();
        }

        bool isFullyEligible() const noexcept
        {
            return evaluations > 0 &&
                targetVisibilitySatisfied &&
                (!requireDarkSky || darkSkySatisfied);
        }
    };

    // 전체 관측 세션의 관측 환경 분석 결과
    struct SessionVisibilityResult
    {
        std::string sessionId;

        std::vector<ObservationVisibilityResult> exposureResults;

        double minimumTargetAltitudeDeg{90.0};
        double maximumTargetAltitudeDeg{-90.0};
        double averageTargetAltitudeDeg{0.0};

        double minimumSolarAltitudeDeg{90.0};
        double maximumSolarAltitudeDeg{-90.0};

        double totalExposureSeconds{0.0};
        double eligibleExposureSeconds{0.0};

        double maximumSampleGapSeconds{0.0};

        std::size_t evaluations{0};

        bool targetVisibilitySatisfied{false};
        bool darkSkySatisfied{false};
        bool requireDarkSky{true};

        bool usedApproximateModel{true};

        bool isFullyEligible() const noexcept
        {
            return !exposureResults.empty() &&
                targetVisibilitySatisfied &&
                (!requireDarkSky || darkSkySatisfied);
        }

        double getEligibleExposureRatio() const noexcept
        {
            return totalExposureSeconds > 0.0
                ? eligibleExposureSeconds /
                    totalExposureSeconds
                : 0.0;
        }
    };
}