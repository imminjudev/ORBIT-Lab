#include "conjunction/ConjunctionIntervalMerger.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using PairKey = std::pair<int, int>;

        // A/B와 B/A를 동일 위성 쌍으로 식별
        PairKey getPairKey(
            const ConjunctionCharacteristics& item
        )
        {
            const int a = item.event.primaryNoradId;
            const int b = item.event.secondaryNoradId;

            return {
                std::min(a, b),
                std::max(a, b)
            };
        }

        // 원본 근접 접근 이벤트 검증
        void validateEncounter(
            const ConjunctionCharacteristics& item
        )
        {
            const auto& event = item.event;

            if (!event.refined ||
                !event.closestApproach ||
                !item.interval)
            {
                throw std::invalid_argument(
                    "Resolved encounter is required"
                );
            }

            const auto& motion =
                event.closestApproach.value();

            const auto& interval =
                item.interval.value();

            if (event.primaryNoradId <= 0 ||
                event.secondaryNoradId <= 0 ||
                event.primaryNoradId ==
                    event.secondaryNoradId ||
                motion.primaryNoradId !=
                    event.primaryNoradId ||
                motion.secondaryNoradId !=
                    event.secondaryNoradId)
            {
                throw std::invalid_argument(
                    "Invalid satellite pair"
                );
            }

            if (!std::isfinite(motion.distance) ||
                motion.distance < 0.0 ||
                !std::isfinite(motion.relativeSpeed) ||
                motion.relativeSpeed < 0.0 ||
                !std::isfinite(event.screeningThresholdKm) ||
                event.screeningThresholdKm <= 0.0 ||
                !event.isWithinThreshold())
            {
                throw std::invalid_argument(
                    "Invalid encounter distance or speed"
                );
            }

            if (event.searchStart >= event.searchEnd ||
                interval.entryTime < event.searchStart ||
                interval.exitTime > event.searchEnd ||
                interval.entryTime > motion.timestamp ||
                interval.exitTime < motion.timestamp)
            {
                throw std::invalid_argument(
                    "Invalid encounter interval"
                );
            }

            if ((interval.clippedAtStart &&
                 interval.entryTime != event.searchStart) ||
                (interval.clippedAtEnd &&
                 interval.exitTime != event.searchEnd))
            {
                throw std::invalid_argument(
                    "Invalid clipped encounter boundary"
                );
            }

            if (!std::isfinite(
                    interval.entryUncertaintySeconds
                ) ||
                !std::isfinite(
                    interval.exitUncertaintySeconds
                ) ||
                interval.entryUncertaintySeconds < 0.0 ||
                interval.exitUncertaintySeconds < 0.0)
            {
                throw std::invalid_argument(
                    "Invalid boundary uncertainty"
                );
            }
        }

        // 대표 최근접 이벤트 선택
        bool isBetterRepresentative(
            const ConjunctionCharacteristics& candidate,
            const ConjunctionCharacteristics& current
        )
        {
            const auto& a =
                candidate.event.closestApproach.value();

            const auto& b =
                current.event.closestApproach.value();

            if (a.distance != b.distance)
            {
                return a.distance < b.distance;
            }

            if (a.timestamp != b.timestamp)
            {
                return a.timestamp < b.timestamp;
            }

            return candidate.event.primaryNoradId <
                   current.event.primaryNoradId;
        }

        // 하나의 원본 이벤트를 초기 통합 구간으로 변환
        MergedConjunction createMerged(
            const ConjunctionCharacteristics& item
        )
        {
            MergedConjunction result;

            result.representative = item;
            result.interval = item.interval.value();
            result.sourceCount = 1;

            return result;
        }

        // 분석 설정이 동일한지 검사
        bool sameSearch(
            const ConjunctionEvent& a,
            const ConjunctionEvent& b
        )
        {
            return a.searchStart == b.searchStart &&
                   a.searchEnd == b.searchEnd &&
                   a.screeningThresholdKm ==
                       b.screeningThresholdKm;
        }

        // 두 구간 통합
        void mergeInto(
            MergedConjunction& current,
            const ConjunctionCharacteristics& next
        )
        {
            auto& a = current.interval;
            const auto& b = next.interval.value();

            // 더 이른 진입 경계 선택
            if (b.entryTime < a.entryTime)
            {
                a.entryTime = b.entryTime;
                a.clippedAtStart = b.clippedAtStart;

                a.entryUncertaintySeconds =
                    b.entryUncertaintySeconds;
            }
            else if (b.entryTime == a.entryTime)
            {
                a.clippedAtStart =
                    a.clippedAtStart || b.clippedAtStart;

                a.entryUncertaintySeconds =
                    std::min(
                        a.entryUncertaintySeconds,
                        b.entryUncertaintySeconds
                    );
            }

            // 더 늦은 이탈 경계 선택
            if (b.exitTime > a.exitTime)
            {
                a.exitTime = b.exitTime;
                a.clippedAtEnd = b.clippedAtEnd;

                a.exitUncertaintySeconds =
                    b.exitUncertaintySeconds;
            }
            else if (b.exitTime == a.exitTime)
            {
                a.clippedAtEnd =
                    a.clippedAtEnd || b.clippedAtEnd;

                a.exitUncertaintySeconds =
                    std::min(
                        a.exitUncertaintySeconds,
                        b.exitUncertaintySeconds
                    );
            }

            // 기존 원본 후보에서 수행한 평가 횟수의 합
            a.evaluations += b.evaluations;

            ++current.sourceCount;

            // 더 작은 최근접 거리의 이벤트 보존
            if (isBetterRepresentative(
                    next,
                    current.representative
                ))
            {
                current.representative = next;
            }
        }
    }

    std::vector<MergedConjunction>
    ConjunctionIntervalMerger::merge(
        const std::vector<ConjunctionCharacteristics>&
            encounters
    )
    {
        std::vector<MergedConjunction> result;

        if (encounters.empty())
        {
            return result;
        }

        // 원본 객체 복사 없이 포인터 배열만 정렬
        std::vector<const ConjunctionCharacteristics*>
            ordered;

        ordered.reserve(encounters.size());

        for (const auto& encounter : encounters)
        {
            validateEncounter(encounter);

            // 하나의 분석 실행에서 나온 결과만 통합
            if (!sameSearch(
                    encounter.event,
                    encounters.front().event
                ))
            {
                throw std::invalid_argument(
                    "Mixed conjunction search settings"
                );
            }

            ordered.push_back(&encounter);
        }

        // 위성 쌍 -> 진입 시각 -> 이탈 시각 순 정렬
        std::sort(
            ordered.begin(),
            ordered.end(),

            [](const ConjunctionCharacteristics* a,
               const ConjunctionCharacteristics* b)
            {
                const auto keyA = getPairKey(*a);
                const auto keyB = getPairKey(*b);

                if (keyA != keyB)
                {
                    return keyA < keyB;
                }

                const auto& intervalA =
                    a->interval.value();

                const auto& intervalB =
                    b->interval.value();

                if (intervalA.entryTime !=
                    intervalB.entryTime)
                {
                    return intervalA.entryTime <
                           intervalB.entryTime;
                }

                if (intervalA.exitTime !=
                    intervalB.exitTime)
                {
                    return intervalA.exitTime <
                           intervalB.exitTime;
                }

                return isBetterRepresentative(*a, *b);
            }
        );

        result.reserve(ordered.size());

        result.push_back(
            createMerged(*ordered.front())
        );

        // 정렬된 구간을 순차적으로 통합
        for (std::size_t i = 1;
             i < ordered.size();
             ++i)
        {
            const auto& next = *ordered[i];

            auto& current = result.back();

            const bool samePair =
                getPairKey(current.representative) ==
                getPairKey(next);

            const bool overlaps =
                next.interval->entryTime <=
                current.interval.exitTime;

            if (samePair && overlaps)
            {
                mergeInto(current, next);
            }
            else
            {
                result.push_back(
                    createMerged(next)
                );
            }
        }

        return result;
    }
}