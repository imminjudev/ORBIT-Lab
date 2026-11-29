#pragma once

#include <string>
#include <cstddef>

#include "core/TimeUtils.hpp"
#include "astronomy/ObservationSession.hpp"

namespace orbit
{
    // 관측 스케줄 최적화 요청
    class ObservationOptimizationRequest
    {
    private:
        std::string targetId_;

        TimeUtils::TimePoint earliestStartTime_;
        TimeUtils::TimePoint latestEndTime_;

        double exposureSeconds_;
        double gapSeconds_;
        std::size_t exposureCount_;

        double positionAngleDeg_;

        ObservationSession baselineSession_;

    public:
        ObservationOptimizationRequest(
            const std::string& targetId,
            const TimeUtils::TimePoint& earliestStartTime,
            const TimeUtils::TimePoint& latestEndTime,
            double exposureSeconds,
            double gapSeconds,
            std::size_t exposureCount,
            double positionAngleDeg = 0.0
        );

        const std::string& getTargetId() const noexcept;

        const TimeUtils::TimePoint&
        getEarliestStartTime() const noexcept;

        const TimeUtils::TimePoint&
        getLatestEndTime() const noexcept;

        TimeUtils::TimePoint
        getLatestStartTime() const;

        double getExposureSeconds() const noexcept;
        double getGapSeconds() const noexcept;
        std::size_t getExposureCount() const noexcept;
        double getPositionAngleDeg() const noexcept;

        double getSearchWindowSeconds() const;
        double getRequiredSessionSeconds() const;
        double getTotalExposureSeconds() const;
        double getMaximumDelaySeconds() const;

        bool canStartAt(
            const TimeUtils::TimePoint& startTime
        ) const;

        const ObservationSession&
        getBaselineSession() const noexcept;

        // 지정된 시작 시각에 관측 세션 생성
        ObservationSession createSession(
            const TimeUtils::TimePoint& startTime
        ) const;
    };
}