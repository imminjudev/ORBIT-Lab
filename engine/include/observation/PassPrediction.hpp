
#pragma once

#include <string>
#include <optional>

#include "core/TimeUtils.hpp"
#include "coordinates/TopocentricCoordinate.hpp"

namespace orbit
{
    // 위성 통과 중 특정 시점의 관측 정보
    struct PassEvent
    {
        TimeUtils::TimePoint timestamp{};

        TopocentricCoordinate observation{};
    };

    // 하나의 위성 통과 예측 결과
    struct PassPrediction
    {
        int noradId{0};

        std::string satelliteName;
        std::string observerName;

        // 관측 시작 시점
        PassEvent aos;

        // 관측 종료 시점
        PassEvent los;

        // 최대 고도각 시점
        PassEvent maxElevation;

        // 최근접 시점
        std::optional<PassEvent> closestApproach;

        // 탐색 구간에 의해 잘린 통과 여부
        bool clippedAtStart{false};
        bool clippedAtEnd{false};

        // 관측 기준 고도각 (degrees)
        double minElevation{0.0};

        // 통과 지속 시간 (seconds)
        double getDurationSeconds() const
        {
            return TimeUtils::minutesBetween(
                aos.timestamp,
                los.timestamp
            ) * 60.0;
        }

        // 통과 지속 시간 (minutes)
        double getDurationMinutes() const
        {
            return TimeUtils::minutesBetween(
                aos.timestamp,
                los.timestamp
            );
        }
    };
}
