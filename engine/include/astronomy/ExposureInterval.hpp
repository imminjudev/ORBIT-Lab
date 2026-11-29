#pragma once

#include <string>

#include "core/TimeUtils.hpp"

namespace orbit
{
    // 하나의 망원경 노출 시간 구간
    //
    // 시간 범위는 [startTime, endTime)으로 정의한다.
    class ExposureInterval
    {
    private:
        // 노출 식별번호
        std::string id_;

        // 관측 대상 천체 식별번호
        std::string targetId_;

        // 노출 시작 및 종료 시각
        TimeUtils::TimePoint startTime_;
        TimeUtils::TimePoint endTime_;

        // 문자열 유효성 검사
        static void validateText(
            const std::string& value,
            const std::string& fieldName
        );

        // 노출 시간 범위 검사
        static void validateInterval(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        );

    public:
        // ====================================
        // 1. 생성자
        // ====================================

        ExposureInterval(
            const std::string& id,
            const std::string& targetId,
            const TimeUtils::TimePoint& startTime,
            const TimeUtils::TimePoint& endTime
        );

        // ====================================
        // 2. 기본 Getter
        // ====================================

        const std::string& getId() const noexcept;

        const std::string& getTargetId() const noexcept;

        const TimeUtils::TimePoint&
        getStartTime() const noexcept;

        const TimeUtils::TimePoint&
        getEndTime() const noexcept;

        // ====================================
        // 3. 노출 지속 시간
        // ====================================

        double getDurationSeconds() const noexcept;

        double getDurationMinutes() const noexcept;

        // ====================================
        // 4. 시간 포함 여부
        // ====================================

        // 시작 시각은 포함하고 종료 시각은 제외한다.
        bool contains(
            const TimeUtils::TimePoint& time
        ) const noexcept;

        // ====================================
        // 5. 시간 구간 중첩 판정
        // ====================================

        // 양의 지속 시간을 가진 중첩이 존재하는지 확인
        bool overlaps(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        // 다른 노출 구간과의 시간 중첩 검사
        bool overlaps(
            const ExposureInterval& other
        ) const noexcept;

        // ====================================
        // 6. 중첩 지속 시간 계산
        // ====================================

        // 주어진 시간 구간과의 중첩 시간 (seconds)
        double getOverlapDurationSeconds(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        // 다른 노출 구간과의 중첩 시간
        double getOverlapDurationSeconds(
            const ExposureInterval& other
        ) const noexcept;

        // ====================================
        // 7. 중첩 비율 계산
        // ====================================

        // 현재 노출 시간 대비 중첩 비율
        //
        // 반환 범위: 0.0 ~ 1.0
        double getOverlapRatio(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;
    };
}