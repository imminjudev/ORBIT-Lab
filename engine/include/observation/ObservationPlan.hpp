
#pragma once

#include <string>
#include <vector>
#include <cstddef>

#include "core/TimeUtils.hpp"
#include "observation/OpticalVisibility.hpp"

namespace orbit
{
    // 관측 평가 요소별 점수
    struct ObservationScore
    {
        double elevationScore{0.0};
        double durationScore{0.0};
        double illuminationScore{0.0};
        double darknessScore{0.0};
        double rangeScore{0.0};

        // 전체 점수 (0 ~ 100)
        double getTotalScore() const
        {
            return elevationScore
                + durationScore
                + illuminationScore
                + darknessScore
                + rangeScore;
        }
    };

    // 하나의 관측 계획 항목
    struct ObservationPlanEntry
    {
        std::size_t rank{0};

        OpticalObservationWindow window;

        ObservationScore score;
    };

    // 전체 관측 계획
    struct ObservationPlan
    {
        std::string observerName;

        TimeUtils::TimePoint startTime{};
        TimeUtils::TimePoint endTime{};

        std::size_t totalSatellites{0};

        std::size_t totalGeometricPasses{0};

        std::size_t totalOpticalWindows{0};

        std::vector<ObservationPlanEntry> entries;

        // 전체 후보 구간의 누적 지속 시간
        double getTotalDurationSeconds() const
        {
            double total = 0.0;

            for (const auto& entry : entries)
            {
                total +=
                    entry.window.getDurationSeconds();
            }

            return total;
        }

        double getTotalDurationMinutes() const
        {
            return getTotalDurationSeconds()
                / 60.0;
        }
    };
}
