#pragma once

#include <vector>

#include "astronomy/ExposureInterval.hpp"
#include "astronomy/InterferenceInterval.hpp"

namespace orbit
{
    // 위성 방해 후보 시간 구간 병합
    class InterferenceIntervalMerger
    {
    private:
        // 시작 시각 기준 정렬
        static bool compareIntervals(
            const InterferenceTimeSpan& left,
            const InterferenceTimeSpan& right
        ) noexcept;

    public:
        InterferenceIntervalMerger() = delete;

        // ====================================
        // 1. 시간 구간 병합
        // ====================================

        static std::vector<InterferenceTimeSpan> merge(
            const std::vector<InterferenceTimeSpan>& intervals
        );

        // 위성별 방해 후보 구간 병합
        static std::vector<InterferenceTimeSpan> merge(
            const std::vector<InterferenceInterval>& intervals
        );

        // ====================================
        // 2. 지속 시간 계산
        // ====================================

        // 중복을 포함한 단순 지속 시간 합계
        static double calculateTotalDurationSeconds(
            const std::vector<InterferenceTimeSpan>& intervals
        );

        // 중복 제거 이후 지속 시간
        static double calculateMergedDurationSeconds(
            const std::vector<InterferenceTimeSpan>& intervals
        );

        // ====================================
        // 3. 병합 결과 유효성 검사
        // ====================================

        // 모든 구간이 유효하고 정렬되어 있으며
        // 중첩 또는 인접 구간이 없는지 확인한다.
        static bool isMerged(
            const std::vector<InterferenceTimeSpan>& intervals
        ) noexcept;

        // ====================================
        // 4. 노출 구간으로 제한
        // ====================================

        static std::vector<InterferenceTimeSpan> clipToExposure(
            const ExposureInterval& exposure,
            const std::vector<InterferenceTimeSpan>& intervals
        );

        // ====================================
        // 5. 방해 후보 미검출 구간 추출
        // ====================================

        // 노출 구간에서 검출된 방해 후보 구간을
        // 제외한 나머지 시간 구간을 반환한다.
        //
        // 실제로 안전한 관측 구간을 보장하지 않는다.
        static std::vector<InterferenceTimeSpan>
        findUnobstructedIntervals(
            const ExposureInterval& exposure,
            const std::vector<InterferenceTimeSpan>& intervals
        );
    };
}