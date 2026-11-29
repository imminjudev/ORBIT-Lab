#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>

#include "core/TimeUtils.hpp"

namespace orbit
{
    // ====================================
    // 1. 방해 시간 구간
    // ====================================

    // 양의 지속 시간을 가진 반개구간
    // [startTime, endTime)
    //
    // 위성별 중첩 구간 및 병합 구간에
    // 공통으로 사용한다.
    struct InterferenceTimeSpan
    {
        TimeUtils::TimePoint startTime{};
        TimeUtils::TimePoint endTime{};

        bool isValid() const noexcept
        {
            if (startTime >= endTime)
            {
                return false;
            }

            using Duration =
                TimeUtils::TimePoint::duration;

            const auto start =
                startTime.time_since_epoch();

            const auto end =
                endTime.time_since_epoch();

            // duration 표현 범위 초과 방지
            if (
                start < Duration::zero() &&
                end > Duration::max() + start
            )
            {
                return false;
            }

            return true;
        }

        void validate() const
        {
            if (!isValid())
            {
                throw std::invalid_argument(
                    "Invalid interference time span."
                );
            }
        }

        double getDurationSeconds() const
        {
            validate();

            return std::chrono::duration<double>(
                endTime - startTime
            ).count();
        }

        bool contains(
            const TimeUtils::TimePoint& time
        ) const noexcept
        {
            return
                startTime <= time &&
                time < endTime;
        }

        bool overlaps(
            const InterferenceTimeSpan& other
        ) const noexcept
        {
            return
                isValid() &&
                other.isValid() &&
                startTime < other.endTime &&
                other.startTime < endTime;
        }
    };

    // ====================================
    // 2. 개별 위성 방해 후보 구간
    // ====================================

    struct InterferenceInterval
    {
        // 노출 및 천체 식별 정보
        std::string exposureId;
        std::string targetId;

        // 위성 식별 정보
        int noradId{0};
        std::string satelliteName;

        // 노출 시간과 위성 통과 시간이
        // 실제로 중첩되는 구간
        InterferenceTimeSpan span;

        // ====================================
        // 3. 원본 분석 추적 정보
        // ====================================

        // 입력 FOVCrossingAnalysisResult 인덱스
        std::size_t sourceAnalysisIndex{0};

        // 원본 분석의 events 벡터 인덱스
        std::size_t sourceEventIndex{0};

        // 원본 위성 통과 구간
        TimeUtils::TimePoint sourceEntryTime{};
        TimeUtils::TimePoint sourceExitTime{};

        // 원본 통과 이벤트 전체에서의
        // 최소 각거리 (degrees)
        //
        // 현재 노출 중첩 구간 내부의
        // 최소 각거리와는 다를 수 있다.
        double sourceMinimumAngularSeparationDeg{0.0};

        // ====================================
        // 4. 원본 이벤트 경계 정보
        // ====================================

        bool sourceEntryClipped{false};
        bool sourceExitClipped{false};

        bool sourceEntryRefined{false};
        bool sourceExitRefined{false};

        std::optional<double>
            sourceEntryBoundaryWidthSeconds;

        std::optional<double>
            sourceExitBoundaryWidthSeconds;

        // ====================================
        // 5. 분석 품질 정보
        // ====================================

        bool usedApproximateFrameTransform{true};

        // 원본 통과 이벤트 내부에서
        // 짧은 이탈이 발견되었는지 여부
        bool suspectedDiscontinuity{false};

        // ====================================
        // 6. 기본 Getter
        // ====================================

        const TimeUtils::TimePoint&
        getStartTime() const noexcept
        {
            return span.startTime;
        }

        const TimeUtils::TimePoint&
        getEndTime() const noexcept
        {
            return span.endTime;
        }

        double getDurationSeconds() const
        {
            return span.getDurationSeconds();
        }

        // ====================================
        // 7. 구간 잘림 여부
        // ====================================

        // 노출 시작 시각으로 인해
        // 원본 위성 통과 구간이 잘렸는가?
        bool isStartClippedByExposure()
            const noexcept
        {
            return
                span.startTime > sourceEntryTime;
        }

        // 노출 종료 시각으로 인해
        // 원본 위성 통과 구간이 잘렸는가?
        bool isEndClippedByExposure()
            const noexcept
        {
            return
                span.endTime < sourceExitTime;
        }

        bool isClippedByExposure()
            const noexcept
        {
            return
                isStartClippedByExposure() ||
                isEndClippedByExposure();
        }

        // 원본 통과 이벤트가 분석 범위에
        // 의해 잘렸는지 검사한다.
        bool isSourceEventClipped()
            const noexcept
        {
            return
                sourceEntryClipped ||
                sourceExitClipped;
        }

        // ====================================
        // 8. 품질 경고
        // ====================================

        bool hasUnconvergedBoundary()
            const noexcept
        {
            return
                (!sourceEntryClipped &&
                 !sourceEntryRefined) ||

                (!sourceExitClipped &&
                 !sourceExitRefined);
        }

        bool hasQualityWarnings()
            const noexcept
        {
            return
                usedApproximateFrameTransform ||
                suspectedDiscontinuity ||
                hasUnconvergedBoundary();
        }

        // ====================================
        // 9. 기본 유효성 검사
        // ====================================

        bool isValid() const noexcept
        {
            return
                noradId > 0 &&
                !exposureId.empty() &&
                !targetId.empty() &&
                span.isValid() &&

                sourceEntryTime <= span.startTime &&
                span.endTime <= sourceExitTime;
        }
    };
}