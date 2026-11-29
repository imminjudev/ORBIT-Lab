#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/TimeUtils.hpp"
#include "astronomy/ExposureInterval.hpp"

namespace orbit
{
    // 단일 망원경의 관측 세션
    //
    // 여러 노출 구간을 시간순으로 관리하며
    // 동일 시간대의 중복 촬영을 허용하지 않는다.
    class ObservationSession
    {
    private:
        std::string id_;
        std::string name_;

        std::vector<ExposureInterval> exposures_;

        // 문자열 유효성 검사
        static void validateText(
            const std::string& value,
            const std::string& fieldName
        );

        // 세션 전체 시간 범위 검사
        static void validateTimeSpan(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        );

        // 노출 목록의 정렬 및 유효성 검사
        static void sortAndValidate(
            std::vector<ExposureInterval>& exposures
        );

    public:
        static constexpr std::size_t
            MAX_EXPOSURES = 1000000;

        // 1. 생성자
        ObservationSession(
            const std::string& id,
            const std::string& name
        );

        // 2. 기본 Getter
        const std::string& getId() const noexcept;

        const std::string& getName() const noexcept;

        const std::vector<ExposureInterval>&
        getExposures() const noexcept;

        std::size_t size() const noexcept;

        bool empty() const noexcept;

        // 3. 노출 구간 관리
        void addExposure(
            const ExposureInterval& exposure
        );

        bool containsExposure(
            const std::string& exposureId
        ) const noexcept;

        // 존재하지 않는 ID는 nullptr 반환
        // 반환 포인터는 노출 목록 수정 시 무효화될 수 있다.
        const ExposureInterval* findExposure(
            const std::string& exposureId
        ) const noexcept;

        // 존재하지 않는 ID는 예외 발생
        const ExposureInterval& getExposure(
            const std::string& exposureId
        ) const;

        bool removeExposure(
            const std::string& exposureId
        );

        void clear() noexcept;

        // 4. 반복 촬영 일정 생성
        //
        // 노출 ID는 prefix-1, prefix-2, ... 형식
        //
        // 마지막 촬영 이후의 대기 시간은
        // 세션 지속 시간에 포함하지 않는다.
        void addRepeatedExposures(
            const std::string& exposureIdPrefix,
            const std::string& targetId,
            const TimeUtils::TimePoint& start,
            double exposureSeconds,
            double gapSeconds,
            std::size_t count
        );

        // 5. 관측 세션 시간 범위
        //
        // 빈 세션에서는 예외를 발생시킨다.
        const TimeUtils::TimePoint&
        getStartTime() const;

        const TimeUtils::TimePoint&
        getEndTime() const;

        double getDurationSeconds() const noexcept;

        // 6. 노출 및 대기 시간 통계
        double getTotalExposureSeconds()
            const noexcept;

        double getIdleDurationSeconds()
            const noexcept;

        // 전체 세션 시간 대비 실제 노출 시간 비율
        //
        // 반환 범위: 0.0 ~ 1.0
        double getDutyCycle() const noexcept;

        // 7. 천체별 노출 정보 조회
        std::vector<ExposureInterval>
        getExposuresForTarget(
            const std::string& targetId
        ) const;

        double getTargetExposureSeconds(
            const std::string& targetId
        ) const noexcept;
    };
}