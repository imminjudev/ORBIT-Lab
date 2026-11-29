#include "astronomy/ObservationOptimizationRequest.hpp"
#include "astronomy/InterferenceInterval.hpp"

#include <chrono>
#include <cmath>
#include <stdexcept>

namespace orbit
{
    // 1. 생성자
    ObservationOptimizationRequest::
        ObservationOptimizationRequest(
            const std::string& targetId,
            const TimeUtils::TimePoint& earliestStartTime,
            const TimeUtils::TimePoint& latestEndTime,
            double exposureSeconds,
            double gapSeconds,
            std::size_t exposureCount,
            double positionAngleDeg
        )
        : targetId_(targetId),
          earliestStartTime_(earliestStartTime),
          latestEndTime_(latestEndTime),
          exposureSeconds_(exposureSeconds),
          gapSeconds_(gapSeconds),
          exposureCount_(exposureCount),
          positionAngleDeg_(positionAngleDeg),
          baselineSession_(
              "OPT-SESSION",
              "Observation Optimization"
          )
    {
        // 1-1. 대상 ID 검증
        if (
            targetId_.find_first_not_of(" \t\r\n") ==
                std::string::npos
        )
        {
            throw std::invalid_argument(
                "Target ID must not be empty."
            );
        }

        // 1-2. 탐색 시간 범위 검증
        const InterferenceTimeSpan searchWindow{
            earliestStartTime_,
            latestEndTime_
        };

        searchWindow.validate();

        // 1-3. 노출 시간 검증
        if (
            !std::isfinite(exposureSeconds_) ||
            exposureSeconds_ <= 0.0
        )
        {
            throw std::invalid_argument(
                "Exposure duration must be positive."
            );
        }

        // 1-4. 노출 간격 검증
        if (
            !std::isfinite(gapSeconds_) ||
            gapSeconds_ < 0.0
        )
        {
            throw std::invalid_argument(
                "Exposure gap must be non-negative."
            );
        }

        // 1-5. 노출 횟수 검증
        if (
            exposureCount_ == 0 ||
            exposureCount_ > ObservationSession::MAX_EXPOSURES
        )
        {
            throw std::invalid_argument(
                "Invalid exposure count."
            );
        }

        // 1-6. 망원경 위치각 검증 및 정규화
        if (!std::isfinite(positionAngleDeg_))
        {
            throw std::invalid_argument(
                "Position angle must be finite."
            );
        }

        positionAngleDeg_ =
            std::fmod(positionAngleDeg_, 360.0);

        if (positionAngleDeg_ < 0.0)
        {
            positionAngleDeg_ += 360.0;
        }

        // 1-7. 기준 관측 세션 생성
        baselineSession_.addRepeatedExposures(
            "EXP",
            targetId_,
            earliestStartTime_,
            exposureSeconds_,
            gapSeconds_,
            exposureCount_
        );

        // 실제 시스템 시계 단위로 생성된 세션 검증
        if (
            baselineSession_.getEndTime() >
            latestEndTime_
        )
        {
            throw std::invalid_argument(
                "Observation session exceeds search window."
            );
        }
    }

    // 2. 기본 Getter
    const std::string&
    ObservationOptimizationRequest::getTargetId()
        const noexcept
    {
        return targetId_;
    }

    const TimeUtils::TimePoint&
    ObservationOptimizationRequest::getEarliestStartTime()
        const noexcept
    {
        return earliestStartTime_;
    }

    const TimeUtils::TimePoint&
    ObservationOptimizationRequest::getLatestEndTime()
        const noexcept
    {
        return latestEndTime_;
    }

    // 3. 가장 늦은 관측 시작 시각
    TimeUtils::TimePoint
    ObservationOptimizationRequest::getLatestStartTime() const
    {
        const auto duration =
            baselineSession_.getEndTime() -
            baselineSession_.getStartTime();

        return latestEndTime_ - duration;
    }

    double ObservationOptimizationRequest::
        getExposureSeconds() const noexcept
    {
        return exposureSeconds_;
    }

    double ObservationOptimizationRequest::
        getGapSeconds() const noexcept
    {
        return gapSeconds_;
    }

    std::size_t ObservationOptimizationRequest::
        getExposureCount() const noexcept
    {
        return exposureCount_;
    }

    double ObservationOptimizationRequest::
        getPositionAngleDeg() const noexcept
    {
        return positionAngleDeg_;
    }

    // 4. 탐색 구간 길이
    double ObservationOptimizationRequest::
        getSearchWindowSeconds() const
    {
        return std::chrono::duration<double>(
            latestEndTime_ - earliestStartTime_
        ).count();
    }

    // 5. 필요한 전체 세션 길이
    double ObservationOptimizationRequest::
        getRequiredSessionSeconds() const
    {
        return baselineSession_.getDurationSeconds();
    }

    // 6. 순수 노출 시간
    double ObservationOptimizationRequest::
        getTotalExposureSeconds() const
    {
        return baselineSession_.getTotalExposureSeconds();
    }

    // 7. 최대 허용 시작 지연 시간
    double ObservationOptimizationRequest::
        getMaximumDelaySeconds() const
    {
        return std::chrono::duration<double>(
            getLatestStartTime() - earliestStartTime_
        ).count();
    }

    // 8. 시작 시각 유효성 검사
    bool ObservationOptimizationRequest::canStartAt(
        const TimeUtils::TimePoint& startTime
    ) const
    {
        return
            startTime >= earliestStartTime_ &&
            startTime <= getLatestStartTime();
    }

    // 9. 최적화 이전 기준 세션
    const ObservationSession&
    ObservationOptimizationRequest::getBaselineSession()
        const noexcept
    {
        return baselineSession_;
    }

    // 10. 새로운 관측 스케줄 생성
    ObservationSession
    ObservationOptimizationRequest::createSession(
        const TimeUtils::TimePoint& startTime
    ) const
    {
        if (!canStartAt(startTime))
        {
            throw std::invalid_argument(
                "Session start is outside the search window."
            );
        }

        ObservationSession session(
            baselineSession_.getId(),
            baselineSession_.getName()
        );

        session.addRepeatedExposures(
            "EXP",
            targetId_,
            startTime,
            exposureSeconds_,
            gapSeconds_,
            exposureCount_
        );

        if (session.getEndTime() > latestEndTime_)
        {
            throw std::logic_error(
                "Generated session exceeds search window."
            );
        }

        return session;
    }
}