#include "conjunction/ConjunctionRiskClassifier.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        double elapsedMs(
            const Clock::time_point& start
        )
        {
            return std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();
        }
    }

    // --------------------------------
    // 1. 생성자 및 설정 검증
    // --------------------------------

    ConjunctionRiskClassifier::ConjunctionRiskClassifier(
        const ConjunctionRiskConfig& config
    )
        : config_(config)
    {
        const std::array<double, 5> thresholds{
            config_.criticalKm,
            config_.highKm,
            config_.mediumKm,
            config_.lowKm,
            config_.watchKm
        };

        for (std::size_t i = 0;
             i < thresholds.size();
             ++i)
        {
            if (!std::isfinite(thresholds[i]) ||
                thresholds[i] <= 0.0)
            {
                throw std::invalid_argument(
                    "Invalid distance threshold"
                );
            }

            if (i > 0 &&
                thresholds[i] <= thresholds[i - 1])
            {
                throw std::invalid_argument(
                    "Distance thresholds must be increasing"
                );
            }
        }

        if (!std::isfinite(
                config_.associationDistanceKm
            ) ||
            config_.associationDistanceKm <= 0.0 ||
            !std::isfinite(
                config_.associationSpeedKmS
            ) ||
            config_.associationSpeedKmS < 0.0)
        {
            throw std::invalid_argument(
                "Invalid association review configuration"
            );
        }
    }

    const ConjunctionRiskConfig&
    ConjunctionRiskClassifier::getConfig() const
    {
        return config_;
    }

    // --------------------------------
    // 2. 거리 등급 분류
    // --------------------------------

    DistanceBand
    ConjunctionRiskClassifier::classifyDistance(
        double distanceKm
    ) const
    {
        if (!std::isfinite(distanceKm) ||
            distanceKm < 0.0)
        {
            throw std::invalid_argument(
                "Invalid conjunction distance"
            );
        }

        if (distanceKm <= config_.criticalKm)
        {
            return DistanceBand::CriticalDistance;
        }

        if (distanceKm <= config_.highKm)
        {
            return DistanceBand::HighProximity;
        }

        if (distanceKm <= config_.mediumKm)
        {
            return DistanceBand::MediumProximity;
        }

        if (distanceKm <= config_.lowKm)
        {
            return DistanceBand::LowProximity;
        }

        if (distanceKm <= config_.watchKm)
        {
            return DistanceBand::Watch;
        }

        return DistanceBand::Outside;
    }

    // --------------------------------
    // 3. 통합 이벤트 특성 분류
    // --------------------------------

    ClassifiedConjunction
    ConjunctionRiskClassifier::classify(
        const MergedConjunction& conjunction
    ) const
    {
        const auto& event =
            conjunction.representative.event;

        const auto& interval =
            conjunction.interval;

        if (!event.refined ||
            !event.closestApproach ||
            conjunction.sourceCount == 0)
        {
            throw std::invalid_argument(
                "Invalid merged conjunction"
            );
        }

        const auto& motion =
            event.closestApproach.value();

        if (!std::isfinite(motion.relativeSpeed) ||
            motion.relativeSpeed < 0.0)
        {
            throw std::invalid_argument(
                "Invalid relative speed"
            );
        }

        if (event.searchStart >= event.searchEnd ||
            interval.entryTime < event.searchStart ||
            interval.exitTime > event.searchEnd ||
            interval.entryTime > motion.timestamp ||
            interval.exitTime < motion.timestamp)
        {
            throw std::invalid_argument(
                "Invalid merged encounter interval"
            );
        }

        ClassifiedConjunction result;

        result.conjunction = conjunction;

        // 거리 등급은 독립적으로 유지
        result.band =
            classifyDistance(motion.distance);

        // 탐색 기간 전체가 기준 거리 이내였는지 검사
        result.persistentProximity =
            interval.clippedAtStart &&
            interval.clippedAtEnd &&
            interval.entryTime == event.searchStart &&
            interval.exitTime == event.searchEnd;

        // 대표 최근접 시각의 거리와 상대 속도 검사
        result.lowRelativeMotion =
            motion.distance <=
                config_.associationDistanceKm &&
            motion.relativeSpeed <=
                config_.associationSpeedKmS;

        // 둘 중 하나라도 해당하면 추가 검토
        result.requiresAssociationReview =
            result.persistentProximity ||
            result.lowRelativeMotion;

        return result;
    }

    // --------------------------------
    // 4. 전체 결과 정렬
    // --------------------------------

    void ConjunctionRiskClassifier::sortEntries(
        std::vector<ClassifiedConjunction>& entries
    )
    {
        for (const auto& entry : entries)
        {
            const auto& event =
                entry.conjunction.representative.event;

            if (!event.closestApproach ||
                !std::isfinite(
                    event.closestApproach->distance
                ) ||
                event.closestApproach->distance < 0.0)
            {
                throw std::invalid_argument(
                    "Invalid classification sorting input"
                );
            }
        }

        std::stable_sort(
            entries.begin(),
            entries.end(),

            [](const ClassifiedConjunction& a,
               const ClassifiedConjunction& b)
            {
                // 1순위: 거리 등급
                if (a.band != b.band)
                {
                    return static_cast<int>(a.band) <
                           static_cast<int>(b.band);
                }

                const auto& eventA =
                    a.conjunction.representative.event;

                const auto& eventB =
                    b.conjunction.representative.event;

                const auto& first =
                    eventA.closestApproach.value();

                const auto& second =
                    eventB.closestApproach.value();

                // 2순위: 최근접 거리
                if (first.distance != second.distance)
                {
                    return first.distance <
                           second.distance;
                }

                // 3순위: 최근접 시각
                if (first.timestamp != second.timestamp)
                {
                    return first.timestamp <
                           second.timestamp;
                }

                // 4순위: NORAD ID
                if (eventA.primaryNoradId !=
                    eventB.primaryNoradId)
                {
                    return eventA.primaryNoradId <
                           eventB.primaryNoradId;
                }

                return eventA.secondaryNoradId <
                       eventB.secondaryNoradId;
            }
        );
    }

    // --------------------------------
    // 5. 전체 카탈로그 결과 후처리
    // --------------------------------

    ConjunctionRiskReport
    ConjunctionRiskClassifier::generate(
        const CatalogConjunctionResult& catalog
    ) const
    {
        const auto totalStart = Clock::now();

        const double threshold =
            catalog.config.search.screeningThresholdKm;

        if (catalog.searchStart >= catalog.searchEnd ||
            !std::isfinite(threshold) ||
            threshold <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid conjunction catalog"
            );
        }

        // 각 이벤트가 동일한 분석 실행에서
        // 생성됐는지 검증
        for (const auto& encounter : catalog.encounters)
        {
            const auto& event = encounter.event;

            if (event.searchStart != catalog.searchStart ||
                event.searchEnd != catalog.searchEnd ||
                event.screeningThresholdKm != threshold)
            {
                throw std::invalid_argument(
                    "Catalog encounter settings mismatch"
                );
            }
        }

        ConjunctionRiskReport report;

        report.searchStart = catalog.searchStart;
        report.searchEnd = catalog.searchEnd;
        report.screeningThresholdKm = threshold;
        report.config = config_;

        auto& stats = report.statistics;

        stats.rawEncounters =
            catalog.encounters.size();

        // 미해결 후보는 삭제하지 않고 보존
        report.unresolved = catalog.unresolved;

        stats.unresolvedCandidates =
            report.unresolved.size();

        // 5-A. 중복 시간 구간 통합
        const auto mergeStart = Clock::now();

        const auto merged =
            ConjunctionIntervalMerger::merge(
                catalog.encounters
            );

        stats.mergingTimeMs =
            elapsedMs(mergeStart);

        stats.mergedEncounters =
            merged.size();

        stats.mergedDuplicates =
            stats.rawEncounters -
            stats.mergedEncounters;

        // 5-B. 거리 등급 및 검토 상태 분류
        const auto classifyStart = Clock::now();

        report.entries.reserve(merged.size());

        std::size_t totalSources = 0;

        for (const auto& conjunction : merged)
        {
            auto entry = classify(conjunction);

            totalSources +=
                conjunction.sourceCount;

            ++stats.bandCounts.at(
                static_cast<std::size_t>(entry.band)
            );

            if (entry.persistentProximity)
            {
                ++stats.persistentProximityCount;
            }

            if (entry.lowRelativeMotion)
            {
                ++stats.lowRelativeMotionCount;
            }

            if (entry.requiresAssociationReview)
            {
                ++stats.associationReviewCount;
            }

            report.entries.push_back(
                std::move(entry)
            );
        }

        // 5-C. 거리 기준 우선순위 정렬
        sortEntries(report.entries);

        stats.classificationTimeMs =
            elapsedMs(classifyStart);

        // 5-D. 통계 검증
        std::size_t bandTotal = 0;

        for (const auto count : stats.bandCounts)
        {
            bandTotal += count;
        }

        if (totalSources != stats.rawEncounters ||
            bandTotal != stats.mergedEncounters ||
            report.entries.size() !=
                stats.mergedEncounters ||
            stats.mergedEncounters +
                stats.mergedDuplicates !=
                stats.rawEncounters)
        {
            throw std::logic_error(
                "Conjunction classification statistics mismatch"
            );
        }

        stats.totalTimeMs =
            elapsedMs(totalStart);

        return report;
    }

    // --------------------------------
    // 6. 거리 등급 문자열 변환
    // --------------------------------

    std::string
    ConjunctionRiskClassifier::bandToString(
        DistanceBand band
    )
    {
        switch (band)
        {
        case DistanceBand::CriticalDistance:
            return "D1 - Critical Distance";

        case DistanceBand::HighProximity:
            return "D2 - High Proximity";

        case DistanceBand::MediumProximity:
            return "D3 - Medium Proximity";

        case DistanceBand::LowProximity:
            return "D4 - Low Proximity";

        case DistanceBand::Watch:
            return "D5 - Watch";

        case DistanceBand::Outside:
            return "Outside Classification Range";

        default:
            throw std::invalid_argument(
                "Unknown distance band"
            );
        }
    }
}