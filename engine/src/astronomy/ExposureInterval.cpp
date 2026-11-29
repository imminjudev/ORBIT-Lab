#include "astronomy/ExposureInterval.hpp"

#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 문자열 유효성 검사
    // ====================================

    void ExposureInterval::validateText(
        const std::string& value,
        const std::string& fieldName
    )
    {
        // 빈 문자열 또는 공백만 존재하는 문자열 거부
        if (
            value.find_first_not_of(" \t\r\n\f\v")
                == std::string::npos
        )
        {
            throw std::invalid_argument(
                fieldName + " must not be empty."
            );
        }
    }

    // ====================================
    // 2. 노출 시간 범위 검사
    // ====================================

    void ExposureInterval::validateInterval(
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    )
    {
        // 노출 시간은 반드시 양수여야 한다.
        if (start >= end)
        {
            throw std::invalid_argument(
                "Exposure end must be later "
                "than exposure start."
            );
        }

        // 시간 차이 계산 시 duration의 표현 범위를
        // 초과하는 입력을 방지한다.
        using Duration =
            TimeUtils::TimePoint::duration;

        const auto startDuration =
            start.time_since_epoch();

        const auto endDuration =
            end.time_since_epoch();

        if (
            startDuration < Duration::zero() &&

            endDuration >
                Duration::max() + startDuration
        )
        {
            throw std::invalid_argument(
                "Exposure interval exceeds "
                "the clock duration range."
            );
        }
    }

    // ====================================
    // 3. 생성자
    // ====================================

    ExposureInterval::ExposureInterval(
        const std::string& id,
        const std::string& targetId,
        const TimeUtils::TimePoint& startTime,
        const TimeUtils::TimePoint& endTime
    )
        : id_(id),
          targetId_(targetId),
          startTime_(startTime),
          endTime_(endTime)
    {
        validateText(id_, "Exposure ID");

        validateText(targetId_, "Target ID");

        validateInterval(startTime_, endTime_);
    }

    // ====================================
    // 4. 기본 Getter
    // ====================================

    const std::string&
    ExposureInterval::getId() const noexcept
    {
        return id_;
    }

    const std::string&
    ExposureInterval::getTargetId() const noexcept
    {
        return targetId_;
    }

    const TimeUtils::TimePoint&
    ExposureInterval::getStartTime() const noexcept
    {
        return startTime_;
    }

    const TimeUtils::TimePoint&
    ExposureInterval::getEndTime() const noexcept
    {
        return endTime_;
    }

    // ====================================
    // 5. 노출 지속 시간
    // ====================================

    double ExposureInterval::
        getDurationSeconds() const noexcept
    {
        return std::chrono::duration<double>(
            endTime_ - startTime_
        ).count();
    }

    double ExposureInterval::
        getDurationMinutes() const noexcept
    {
        return getDurationSeconds() / 60.0;
    }

    // ====================================
    // 6. 시간 포함 여부
    // ====================================

    bool ExposureInterval::contains(
        const TimeUtils::TimePoint& time
    ) const noexcept
    {
        // Half-open interval: [start, end)
        return
            startTime_ <= time &&
            time < endTime_;
    }

    // ====================================
    // 7. 시간 구간 중첩 판정
    // ====================================

    bool ExposureInterval::overlaps(
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        // 위성 통과 이벤트는 지속 시간이
        // 0초인 경우도 존재할 수 있다.
        //
        // 따라서 start == end는 허용한다.
        if (start > end)
        {
            throw std::invalid_argument(
                "Overlap interval end must not "
                "be earlier than its start."
            );
        }

        const auto overlapStart =
            std::max(startTime_, start);

        const auto overlapEnd =
            std::min(endTime_, end);

        // 양의 지속 시간이 존재하는 경우만
        // 중첩으로 판단한다.
        return overlapStart < overlapEnd;
    }

    bool ExposureInterval::overlaps(
        const ExposureInterval& other
    ) const noexcept
    {
        return
            startTime_ < other.endTime_ &&
            other.startTime_ < endTime_;
    }

    // ====================================
    // 8. 중첩 지속 시간 계산
    // ====================================

    double ExposureInterval::
        getOverlapDurationSeconds(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const
    {
        if (!overlaps(start, end))
        {
            return 0.0;
        }

        // 두 구간 중 더 늦은 시작 시각
        const auto overlapStart =
            std::max(startTime_, start);

        // 두 구간 중 더 이른 종료 시각
        const auto overlapEnd =
            std::min(endTime_, end);

        return std::chrono::duration<double>(
            overlapEnd - overlapStart
        ).count();
    }

    double ExposureInterval::
        getOverlapDurationSeconds(
            const ExposureInterval& other
        ) const noexcept
    {
        if (!overlaps(other))
        {
            return 0.0;
        }

        const auto overlapStart =
            std::max(startTime_, other.startTime_);

        const auto overlapEnd =
            std::min(endTime_, other.endTime_);

        return std::chrono::duration<double>(
            overlapEnd - overlapStart
        ).count();
    }

    // ====================================
    // 9. 중첩 비율 계산
    // ====================================

    double ExposureInterval::getOverlapRatio(
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        const double overlapSeconds =
            getOverlapDurationSeconds(
                start,
                end
            );

        const double exposureSeconds =
            getDurationSeconds();

        // 생성자에서 양의 노출 시간을 보장하므로
        // 0으로 나누는 문제가 발생하지 않는다.
        //
        // 부동소수점 연산 오차를 고려해
        // 결과를 0.0 ~ 1.0 범위로 제한한다.
        return std::clamp(
            overlapSeconds / exposureSeconds,
            0.0,
            1.0
        );
    }
}