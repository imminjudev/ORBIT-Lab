#include "astronomy/InterferenceIntervalMerger.hpp"

#include <algorithm>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 시간 구간 비교
    // ====================================

    bool InterferenceIntervalMerger::compareIntervals(
        const InterferenceTimeSpan& left,
        const InterferenceTimeSpan& right
    ) noexcept
    {
        if (left.startTime != right.startTime)
        {
            return left.startTime < right.startTime;
        }

        return left.endTime < right.endTime;
    }

    // ====================================
    // 2. 시간 구간 병합
    // ====================================

    std::vector<InterferenceTimeSpan>
    InterferenceIntervalMerger::merge(
        const std::vector<InterferenceTimeSpan>& intervals
    )
    {
        if (intervals.empty())
        {
            return {};
        }

        // 원본 데이터를 변경하지 않도록 복사
        std::vector<InterferenceTimeSpan> sorted =
            intervals;

        // 모든 입력 구간 검증
        for (const auto& interval : sorted)
        {
            interval.validate();
        }

        // 시작 시각 오름차순 정렬
        std::sort(
            sorted.begin(),
            sorted.end(),
            compareIntervals
        );

        std::vector<InterferenceTimeSpan> merged;

        merged.reserve(sorted.size());

        InterferenceTimeSpan current =
            sorted.front();

        for (std::size_t i = 1;
             i < sorted.size();
             ++i)
        {
            const auto& next = sorted[i];

            // 중첩되거나 서로 인접한 경우 병합
            //
            // [10, 20), [15, 30)
            // -> [10, 30)
            //
            // [10, 20), [20, 30)
            // -> [10, 30)
            if (next.startTime <= current.endTime)
            {
                current.endTime =
                    std::max(
                        current.endTime,
                        next.endTime
                    );
            }
            else
            {
                // 현재 병합 구간 저장
                current.validate();

                merged.push_back(current);

                // 새로운 구간 시작
                current = next;
            }
        }

        // 마지막 병합 구간 저장
        current.validate();

        merged.push_back(current);

        return merged;
    }

    // ====================================
    // 3. 위성별 방해 후보 구간 병합
    // ====================================

    std::vector<InterferenceTimeSpan>
    InterferenceIntervalMerger::merge(
        const std::vector<InterferenceInterval>& intervals
    )
    {
        if (intervals.empty())
        {
            return {};
        }

        std::vector<InterferenceTimeSpan> spans;

        spans.reserve(intervals.size());

        const auto& reference = intervals.front();

        for (const auto& interval : intervals)
        {
            if (!interval.isValid())
            {
                throw std::invalid_argument(
                    "Invalid satellite interference interval."
                );
            }

            // 서로 다른 노출 또는 천체에 대한
            // 방해 후보 구간을 병합하지 않는다.
            if (
                interval.exposureId != reference.exposureId ||
                interval.targetId != reference.targetId
            )
            {
                throw std::invalid_argument(
                    "Interference intervals must belong "
                    "to the same exposure and target."
                );
            }

            spans.push_back(interval.span);
        }

        return merge(spans);
    }

    // ====================================
    // 4. 단순 지속 시간 합계
    // ====================================

    double
    InterferenceIntervalMerger::calculateTotalDurationSeconds(
        const std::vector<InterferenceTimeSpan>& intervals
    )
    {
        double total = 0.0;

        for (const auto& interval : intervals)
        {
            total += interval.getDurationSeconds();
        }

        return total;
    }

    // ====================================
    // 5. 병합 지속 시간 계산
    // ====================================

    double
    InterferenceIntervalMerger::calculateMergedDurationSeconds(
        const std::vector<InterferenceTimeSpan>& intervals
    )
    {
        const auto merged = merge(intervals);

        return calculateTotalDurationSeconds(
            merged
        );
    }

    // ====================================
    // 6. 병합 결과 유효성 검사
    // ====================================

    bool InterferenceIntervalMerger::isMerged(
        const std::vector<InterferenceTimeSpan>& intervals
    ) noexcept
    {
        for (std::size_t i = 0;
             i < intervals.size();
             ++i)
        {
            const auto& current = intervals[i];

            if (!current.isValid())
            {
                return false;
            }

            if (i == 0)
            {
                continue;
            }

            const auto& previous = intervals[i - 1];

            // 정렬되지 않았거나 중첩 또는
            // 인접한 구간이 남아 있는 경우
            if (previous.endTime >= current.startTime)
            {
                return false;
            }
        }

        return true;
    }

    // ====================================
    // 7. 노출 구간으로 제한
    // ====================================

    std::vector<InterferenceTimeSpan>
    InterferenceIntervalMerger::clipToExposure(
        const ExposureInterval& exposure,
        const std::vector<InterferenceTimeSpan>& intervals
    )
    {
        std::vector<InterferenceTimeSpan> clipped;

        clipped.reserve(intervals.size());

        for (const auto& interval : intervals)
        {
            interval.validate();

            const auto start =
                std::max(
                    exposure.getStartTime(),
                    interval.startTime
                );

            const auto end =
                std::min(
                    exposure.getEndTime(),
                    interval.endTime
                );

            // 양의 지속 시간을 가진
            // 중첩 구간만 저장한다.
            if (start < end)
            {
                clipped.push_back(
                    InterferenceTimeSpan{
                        start,
                        end
                    }
                );
            }
        }

        return clipped;
    }

    // ====================================
    // 8. 방해 후보 미검출 구간 추출
    // ====================================

    std::vector<InterferenceTimeSpan>
    InterferenceIntervalMerger::findUnobstructedIntervals(
        const ExposureInterval& exposure,
        const std::vector<InterferenceTimeSpan>& intervals
    )
    {
        // 노출 범위를 벗어난 구간 제거 및 제한
        const auto clipped =
            clipToExposure(
                exposure,
                intervals
            );

        // 중첩 및 인접 구간 병합
        const auto merged =
            merge(clipped);

        std::vector<InterferenceTimeSpan> unobstructed;

        unobstructed.reserve(
            merged.size() + 1
        );

        auto cursor = exposure.getStartTime();

        for (const auto& interval : merged)
        {
            // 이전 방해 구간 종료 시각과
            // 다음 방해 구간 시작 시각 사이
            if (cursor < interval.startTime)
            {
                unobstructed.push_back(
                    InterferenceTimeSpan{
                        cursor,
                        interval.startTime
                    }
                );
            }

            cursor = interval.endTime;
        }

        // 마지막 방해 구간 이후의 남은 노출 시간
        if (cursor < exposure.getEndTime())
        {
            unobstructed.push_back(
                InterferenceTimeSpan{
                    cursor,
                    exposure.getEndTime()
                }
            );
        }

        return unobstructed;
    }
}