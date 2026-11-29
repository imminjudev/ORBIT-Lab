#include "astronomy/AstronomySatelliteStatisticsCalculator.hpp"
#include "astronomy/InterferenceIntervalMerger.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        // 위성별 중간 집계 자료구조
        struct SatelliteAccumulator
        {
            AstronomySatelliteStatistics statistics;

            std::vector<InterferenceTimeSpan> geometricIntervals;
            std::vector<InterferenceTimeSpan> brightIntervals;
            std::vector<InterferenceTimeSpan> unknownIntervals;

            std::set<std::string> geometricAffectedExposures;
            std::set<std::string> brightAffectedExposures;

            std::size_t coveredExposureCount{0};
        };

        using AccumulatorMap =
            std::map<int, SatelliteAccumulator>;

        // 등록된 위성 조회
        SatelliteAccumulator& findSatellite(
            AccumulatorMap& accumulators,
            int noradId
        )
        {
            const auto it = accumulators.find(noradId);

            if (it == accumulators.end())
            {
                throw std::invalid_argument(
                    "Unexpected satellite NORAD ID."
                );
            }

            return it->second;
        }

        // 가장 밝은 겉보기 등급 갱신
        void updateBrightestMagnitude(
            std::optional<double>& current,
            const std::optional<double>& candidate
        )
        {
            if (!candidate || !std::isfinite(*candidate))
            {
                return;
            }

            if (!current || *candidate < *current)
            {
                current = candidate;
            }
        }

        // 구간 목록 추가
        void appendIntervals(
            std::vector<InterferenceTimeSpan>& destination,
            const std::vector<InterferenceTimeSpan>& source
        )
        {
            destination.insert(
                destination.end(),
                source.begin(),
                source.end()
            );
        }
    }

    // ====================================
    // 1. 위성별 통계 계산
    // ====================================

    std::vector<AstronomySatelliteStatistics>
    AstronomySatelliteStatisticsCalculator::calculate(
        const std::vector<int>& expectedSatelliteIds,
        const std::vector<FOVCrossingAnalysisResult>& crossingAnalyses,
        const AstronomyReportSession& session
    )
    {
        if (expectedSatelliteIds.empty())
        {
            throw std::invalid_argument(
                "Expected satellite IDs must not be empty."
            );
        }

        if (session.brightness && !session.geometric)
        {
            throw std::invalid_argument(
                "Brightness analysis requires geometric analysis."
            );
        }

        AccumulatorMap accumulators;

        // ====================================
        // 2. 위성별 집계 자료구조 초기화
        // ====================================

        for (const int noradId : expectedSatelliteIds)
        {
            if (noradId <= 0)
            {
                throw std::invalid_argument(
                    "Invalid satellite NORAD ID."
                );
            }

            const auto [it, inserted] =
                accumulators.try_emplace(noradId);

            if (!inserted)
            {
                throw std::invalid_argument(
                    "Duplicate satellite NORAD ID."
                );
            }

            auto& statistics = it->second.statistics;

            statistics.noradId = noradId;

            statistics.satelliteName =
                "NORAD-" + std::to_string(noradId);

            statistics.geometricAnalysisPerformed =
                session.hasGeometricAnalysis();

            statistics.brightnessAnalysisPerformed =
                session.hasBrightnessAnalysis();

            if (statistics.brightnessAnalysisPerformed)
            {
                statistics.brightOverlapSeconds = 0.0;
                statistics.unknownOverlapSeconds = 0.0;
            }
        }

        // ====================================
        // 3. 전체 탐색 범위 FOV 통과 통계
        // ====================================

        for (const auto& analysis : crossingAnalyses)
        {
            auto& accumulator = findSatellite(
                accumulators,
                analysis.noradId
            );

            auto& statistics = accumulator.statistics;

            if (statistics.hasCrossingAnalysis)
            {
                throw std::invalid_argument(
                    "Duplicate satellite crossing analysis."
                );
            }

            if (!analysis.satelliteName.empty())
            {
                statistics.satelliteName =
                    analysis.satelliteName;
            }

            statistics.hasCrossingAnalysis = true;

            statistics.crossingEventCount =
                analysis.getEventCount();

            statistics.crossingDurationSeconds =
                analysis.getTotalDurationSeconds();

            statistics.qualityWarnings |=
                analysis.usedApproximateFrameTransform ||
                analysis.hasRefinementWarnings() ||
                analysis.hasDetectedDiscontinuity();
        }

        // ====================================
        // 4. 기하학적 방해 통계
        // ====================================

        if (session.geometric)
        {
            const auto& geometric = *session.geometric;

            if (
                geometric.sessionId != session.session.getId() ||
                geometric.getExposureCount() != session.session.size()
            )
            {
                throw std::invalid_argument(
                    "Geometric session mismatch."
                );
            }

            std::set<std::string> processedExposures;

            for (const auto& exposure : geometric.exposureResults)
            {
                const auto& exposureId =
                    exposure.getExposureId();

                const auto* original =
                    session.session.findExposure(exposureId);

                if (
                    original == nullptr ||
                    !processedExposures.insert(exposureId).second ||
                    original->getTargetId() != exposure.getTargetId() ||
                    original->getStartTime() != exposure.exposure.getStartTime() ||
                    original->getEndTime() != exposure.exposure.getEndTime()
                )
                {
                    throw std::invalid_argument(
                        "Geometric exposure mismatch."
                    );
                }

                // 4-1. 위성별 분석 범위 확인
                std::set<int> processedCoverage;

                for (const auto& coverage : exposure.coverage)
                {
                    auto& accumulator = findSatellite(
                        accumulators,
                        coverage.noradId
                    );

                    if (!processedCoverage.insert(
                        coverage.noradId
                    ).second)
                    {
                        throw std::invalid_argument(
                            "Duplicate satellite coverage."
                        );
                    }

                    if (coverage.coversEntireExposure(
                        exposure.exposure
                    ))
                    {
                        ++accumulator.coveredExposureCount;
                    }

                    accumulator.statistics.qualityWarnings |=
                        coverage.usedApproximateFrameTransform ||
                        coverage.sourceHasRefinementWarnings ||
                        !coverage.coversEntireExposure(
                            exposure.exposure
                        );
                }

                // 4-2. 위성별 방해 구간 집계
                for (const auto& interval :
                     exposure.interferenceIntervals)
                {
                    auto& accumulator = findSatellite(
                        accumulators,
                        interval.noradId
                    );

                    if (
                        interval.exposureId != exposureId ||
                        interval.targetId != exposure.getTargetId() ||
                        !interval.isValid() ||
                        interval.getStartTime() < original->getStartTime() ||
                        interval.getEndTime() > original->getEndTime()
                    )
                    {
                        throw std::invalid_argument(
                            "Invalid satellite interference interval."
                        );
                    }

                    auto& statistics =
                        accumulator.statistics;

                    ++statistics.interferenceIntervalCount;

                    accumulator.geometricIntervals.push_back(
                        interval.span
                    );

                    accumulator.geometricAffectedExposures.insert(
                        exposureId
                    );

                    statistics.qualityWarnings |=
                        interval.hasQualityWarnings();
                }
            }
        }

        // ====================================
        // 5. 밝기 기반 방해 통계
        // ====================================

        if (session.brightness)
        {
            const auto& brightness = *session.brightness;

            if (
                brightness.sessionId != session.session.getId() ||
                brightness.getExposureCount() != session.session.size()
            )
            {
                throw std::invalid_argument(
                    "Brightness session mismatch."
                );
            }

            std::set<std::string> processedExposures;

            for (const auto& exposure : brightness.exposureResults)
            {
                const auto& exposureId =
                    exposure.getExposureId();

                const auto* original =
                    session.session.findExposure(exposureId);

                if (
                    original == nullptr ||
                    !processedExposures.insert(exposureId).second ||
                    original->getTargetId() != exposure.getTargetId() ||
                    original->getStartTime() !=
                        exposure.geometricResult.exposure.getStartTime() ||
                    original->getEndTime() !=
                        exposure.geometricResult.exposure.getEndTime()
                )
                {
                    throw std::invalid_argument(
                        "Brightness exposure mismatch."
                    );
                }

                for (const auto& interval :
                     exposure.intervalResults)
                {
                    auto& accumulator = findSatellite(
                        accumulators,
                        interval.getNoradId()
                    );

                    auto& statistics =
                        accumulator.statistics;

                    // 5-1. 밝은 방해 구간
                    appendIntervals(
                        accumulator.brightIntervals,
                        interval.brightIntervals
                    );

                    // 5-2. 미확인 방해 구간
                    appendIntervals(
                        accumulator.unknownIntervals,
                        interval.unknownIntervals
                    );

                    if (interval.hasBrightInterference())
                    {
                        accumulator.brightAffectedExposures.insert(
                            exposureId
                        );
                    }

                    // 5-3. 밝기 평가 횟수
                    statistics.brightnessEvaluations +=
                        interval.evaluations;

                    // 5-4. 가장 밝은 겉보기 등급
                    updateBrightestMagnitude(
                        statistics.brightestMagnitude,
                        interval.brightestMagnitude
                    );

                    statistics.qualityWarnings |=
                        interval.hasQualityWarnings() ||
                        interval.hasUnknownIntervals() ||
                        !interval.hasPhotometricProperties;
                }
            }
        }

        // ====================================
        // 6. 최종 위성별 통계 계산
        // ====================================

        std::vector<AstronomySatelliteStatistics> result;

        result.reserve(accumulators.size());

        for (auto& [noradId, accumulator] : accumulators)
        {
            auto& statistics = accumulator.statistics;

            // 6-1. 기하학적 중첩 시간
            statistics.geometricOverlapSeconds =
                InterferenceIntervalMerger::
                    calculateMergedDurationSeconds(
                        accumulator.geometricIntervals
                    );

            statistics.geometricAffectedExposureCount =
                accumulator.geometricAffectedExposures.size();

            // 6-2. 위성별 분석 범위 완전성
            statistics.geometricCoverageComplete =
                statistics.geometricAnalysisPerformed &&
                statistics.hasCrossingAnalysis &&
                !session.session.empty() &&
                accumulator.coveredExposureCount ==
                    session.session.size();

            // 6-3. 밝기 기반 중첩 시간
            if (statistics.brightnessAnalysisPerformed)
            {
                statistics.brightOverlapSeconds =
                    InterferenceIntervalMerger::
                        calculateMergedDurationSeconds(
                            accumulator.brightIntervals
                        );

                statistics.unknownOverlapSeconds =
                    InterferenceIntervalMerger::
                        calculateMergedDurationSeconds(
                            accumulator.unknownIntervals
                        );

                statistics.brightAffectedExposureCount =
                    accumulator.brightAffectedExposures.size();
            }

            // 6-4. 분석 품질 경고
            statistics.qualityWarnings |=
                !statistics.hasCrossingAnalysis ||
                !statistics.geometricCoverageComplete;

            result.push_back(std::move(statistics));
        }

        // 기본 출력 순서: 기하학적 방해 시간 내림차순
        sortByGeometricInterference(result);

        return result;
    }

    // ====================================
    // 7. 기하학적 방해 시간 기준 정렬
    // ====================================

    void AstronomySatelliteStatisticsCalculator::
        sortByGeometricInterference(
            std::vector<AstronomySatelliteStatistics>& statistics
        )
    {
        std::sort(
            statistics.begin(),
            statistics.end(),
            [](const auto& a, const auto& b)
            {
                // 분석을 수행한 위성 우선
                if (
                    a.geometricAnalysisPerformed !=
                    b.geometricAnalysisPerformed
                )
                {
                    return a.geometricAnalysisPerformed;
                }

                // 중첩 시간이 큰 위성 우선
                if (
                    a.geometricOverlapSeconds !=
                    b.geometricOverlapSeconds
                )
                {
                    return a.geometricOverlapSeconds >
                        b.geometricOverlapSeconds;
                }

                // 동률이면 NORAD ID 오름차순
                return a.noradId < b.noradId;
            }
        );
    }

    // ====================================
    // 8. 밝기 기반 방해 시간 기준 정렬
    // ====================================

    void AstronomySatelliteStatisticsCalculator::
        sortByBrightInterference(
            std::vector<AstronomySatelliteStatistics>& statistics
        )
    {
        std::sort(
            statistics.begin(),
            statistics.end(),
            [](const auto& a, const auto& b)
            {
                // 밝기 분석 결과가 있는 위성 우선
                if (
                    a.brightOverlapSeconds.has_value() !=
                    b.brightOverlapSeconds.has_value()
                )
                {
                    return a.brightOverlapSeconds.has_value();
                }

                // 밝기 기반 중첩 시간 비교
                if (
                    a.brightOverlapSeconds &&
                    b.brightOverlapSeconds &&
                    *a.brightOverlapSeconds !=
                        *b.brightOverlapSeconds
                )
                {
                    return *a.brightOverlapSeconds >
                        *b.brightOverlapSeconds;
                }

                // 기하학적 중첩 시간 비교
                if (
                    a.geometricOverlapSeconds !=
                    b.geometricOverlapSeconds
                )
                {
                    return a.geometricOverlapSeconds >
                        b.geometricOverlapSeconds;
                }

                return a.noradId < b.noradId;
            }
        );
    }
}