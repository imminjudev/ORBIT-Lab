
#pragma once

#include <string>
#include <optional>

#include "core/TimeUtils.hpp"

#include "conjunction/RelativeMotion.hpp"

namespace orbit
{
    // 근접 접근 탐색 결과
    struct ConjunctionEvent
    {
        int primaryNoradId{0};
        int secondaryNoradId{0};

        std::string primaryName;
        std::string secondaryName;

        // 근접 접근 분석 범위
        TimeUtils::TimePoint searchStart{};
        TimeUtils::TimePoint searchEnd{};

        // 최근접 시점의 상대 운동 정보
        std::optional<RelativeMotion>
            closestApproach;

        // 근접 접근 판정 거리 (km)
        double screeningThresholdKm{0.0};

        // 탐색 경계에서 최솟값이 발견됐는지
        bool minimumAtBoundary{false};

        // 정밀 탐색 수행 여부
        bool refined{false};

        // Time of Closest Approach
        std::optional<TimeUtils::TimePoint>
        getTCA() const
        {
            if (!closestApproach.has_value())
            {
                return std::nullopt;
            }

            return closestApproach->timestamp;
        }

        // 최근접 거리 (km)
        std::optional<double>
        getMissDistance() const
        {
            if (!closestApproach.has_value())
            {
                return std::nullopt;
            }

            return closestApproach->distance;
        }

        // 최근접 시점 상대 속도 (km/s)
        std::optional<double>
        getRelativeSpeed() const
        {
            if (!closestApproach.has_value())
            {
                return std::nullopt;
            }

            return closestApproach->relativeSpeed;
        }

        // 거리 기반 근접 접근 후보 판정
        bool isWithinThreshold() const
        {
            return closestApproach.has_value()
                && screeningThresholdKm > 0.0
                && closestApproach->distance
                    <= screeningThresholdKm;
        }
    };
}
