#include "conjunction/AllPairsAnalyzer.hpp"
#include "conjunction/RelativeMotionCalculator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_set>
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

    AllPairsAnalyzer::AllPairsAnalyzer(
        const AllPairsConfig& config
    )
        : config_(config),
          detector_(config.search),
          refiner_(config.search.timeTolerance),
          encounterAnalyzer_(config.search.timeTolerance)
    {
        if (config_.maxSatellites < 2)
        {
            throw std::invalid_argument(
                "Invalid maximum satellite count"
            );
        }

        if (config_.method !=
                RefinementMethod::TernarySearch &&
            config_.method !=
                RefinementMethod::Bisection)
        {
            throw std::invalid_argument(
                "Invalid catalog refinement method"
            );
        }
    }

    const AllPairsConfig&
    AllPairsAnalyzer::getConfig() const
    {
        return config_;
    }

    // --------------------------------
    // 1. 위성 쌍 개수 계산
    // --------------------------------

    std::size_t AllPairsAnalyzer::calculatePairCount(
        std::size_t satelliteCount
    )
    {
        if (satelliteCount < 2)
        {
            return 0;
        }

        std::size_t a = satelliteCount;
        std::size_t b = satelliteCount - 1;

        // 곱셈 전 2로 나누어 오버플로 위험 감소
        if (a % 2 == 0)
        {
            a /= 2;
        }
        else
        {
            b /= 2;
        }

        if (a >
            std::numeric_limits<std::size_t>::max() / b)
        {
            throw std::overflow_error(
                "Satellite pair count overflow"
            );
        }

        return a * b;
    }

    // --------------------------------
    // 2. 근접 접근 결과 정렬
    // --------------------------------

    void AllPairsAnalyzer::sortEncounters(
        std::vector<ConjunctionCharacteristics>& encounters
    )
    {
        // 정렬 대상의 유효성 검사
        for (const auto& result : encounters)
        {
            if (!result.event.closestApproach ||
                !std::isfinite(
                    result.event.closestApproach->distance
                ) ||
                result.event.closestApproach->distance < 0.0)
            {
                throw std::invalid_argument(
                    "Invalid encounter sorting input"
                );
            }
        }

        std::sort(
            encounters.begin(),
            encounters.end(),

            [](const ConjunctionCharacteristics& a,
               const ConjunctionCharacteristics& b)
            {
                const auto& first =
                    a.event.closestApproach.value();

                const auto& second =
                    b.event.closestApproach.value();

                // 1순위: 최근접 거리 오름차순
                if (first.distance != second.distance)
                {
                    return first.distance <
                           second.distance;
                }

                // 2순위: 최근접 시각 오름차순
                if (first.timestamp != second.timestamp)
                {
                    return first.timestamp <
                           second.timestamp;
                }

                // 3순위: 첫 번째 위성 ID
                if (a.event.primaryNoradId !=
                    b.event.primaryNoradId)
                {
                    return a.event.primaryNoradId <
                           b.event.primaryNoradId;
                }

                // 4순위: 두 번째 위성 ID
                return a.event.secondaryNoradId <
                       b.event.secondaryNoradId;
            }
        );
    }

    // --------------------------------
    // 3. 전체 카탈로그 분석
    // --------------------------------

    CatalogConjunctionResult AllPairsAnalyzer::analyze(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid catalog search interval"
            );
        }

        if (satellites.size() > config_.maxSatellites)
        {
            throw std::invalid_argument(
                "Maximum satellite count exceeded"
            );
        }

        const auto totalStart = Clock::now();

        CatalogConjunctionResult result;

        result.searchStart = start;
        result.searchEnd = end;
        result.config = config_;

        auto& stats = result.statistics;

        stats.totalSatellites = satellites.size();

        stats.totalPairs =
            calculatePairCount(satellites.size());

        result.pairs.reserve(stats.totalPairs);

        // --------------------------------
        // 4. 위성 식별 번호 검증
        // --------------------------------

        std::unordered_set<int> satelliteIds;

        for (const auto& satellite : satellites)
        {
            if (satellite.noradId <= 0)
            {
                throw std::invalid_argument(
                    "Invalid satellite NORAD ID"
                );
            }

            if (!satelliteIds.insert(
                    satellite.noradId
                ).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite NORAD ID: " +
                    std::to_string(satellite.noradId)
                );
            }
        }

        // --------------------------------
        // 5. 전체 SGP4 초기화
        // --------------------------------

        const auto initializationStart = Clock::now();

        std::vector<SGP4Propagator> propagators;

        propagators.reserve(satellites.size());

        for (const auto& satellite : satellites)
        {
            propagators.emplace_back();

            try
            {
                propagators.back().initialize(satellite);
            }
            catch (const std::exception& error)
            {
                throw std::runtime_error(
                    "SGP4 initialization failed for " +
                    std::to_string(satellite.noradId) +
                    ": " + error.what()
                );
            }
        }

        stats.initializationTimeMs =
            elapsedMs(initializationStart);

        // --------------------------------
        // 6. All-Pairs 순차 탐색
        // --------------------------------

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            for (std::size_t j = i + 1;
                 j < satellites.size();
                 ++j)
            {
                const auto& primary = satellites[i];
                const auto& secondary = satellites[j];

                const auto& primaryPropagator =
                    propagators[i];

                const auto& secondaryPropagator =
                    propagators[j];

                PairConjunctionSummary summary;

                summary.primaryNoradId =
                    primary.noradId;

                summary.secondaryNoradId =
                    secondary.noradId;

                try
                {
                    // 상대 운동 계산 함수
                    ClosestApproachRefiner::Evaluator evaluator =
                        [&](const TimeUtils::TimePoint& time)
                    {
                        return RelativeMotionCalculator::evaluate(
                            primaryPropagator,
                            secondaryPropagator,
                            time
                        );
                    };

                    // ------------------------
                    // 6-A. 기본 시간 샘플링
                    // ------------------------

                    const auto scanStart = Clock::now();

                    const auto scan =
                        detector_.scan(
                            primaryPropagator,
                            secondaryPropagator,
                            start,
                            end
                        );

                    stats.coarseTimeMs +=
                        elapsedMs(scanStart);

                    if (scan.searchStart != start ||
                        scan.searchEnd != end)
                    {
                        throw std::runtime_error(
                            "Catalog scan endpoint mismatch"
                        );
                    }

                    summary.samples =
                        scan.getSampleCount();

                    summary.coarseMinimumDistanceKm =
                        scan.getMinimum().distance;

                    summary.localMinimumCandidates =
                        scan.localMinima.size();

                    stats.coarseEvaluations +=
                        summary.samples;

                    stats.localMinimumCandidates +=
                        summary.localMinimumCandidates;

                    // 정밀화 후 기준 거리 이내인 후보
                    std::vector<RefinementResult>
                        selected;

                    // ------------------------
                    // 6-B. TCA 정밀 탐색
                    // ------------------------

                    const auto refineStart = Clock::now();

                    for (const auto& candidate :
                         scan.localMinima)
                    {
                        auto refinement =
                            refiner_.refine(
                                scan,
                                candidate,
                                evaluator,
                                config_.method
                            );

                        refinement.event.primaryName =
                            primary.name;

                        refinement.event.secondaryName =
                            secondary.name;

                        stats.refinementEvaluations +=
                            refinement.evaluations;

                        if (refinement.usedFallback)
                        {
                            ++stats.fallbackCount;
                        }

                        // 평탄 구간과 미수렴 결과 보존
                        if (!refinement.converged ||
                            !refinement.event.refined)
                        {
                            ++summary.unresolvedCandidates;
                            ++stats.unresolvedCandidates;

                            if (refinement.method ==
                                RefinementMethod::SampledPlateau)
                            {
                                ++stats.sampledPlateaus;
                            }
                            else
                            {
                                ++stats.unconvergedSearches;
                            }

                            result.unresolved.push_back(
                                std::move(refinement)
                            );

                            continue;
                        }

                        // 정밀화 이후 기준 거리 판정
                        if (!refinement.event.isWithinThreshold())
                        {
                            ++summary.outsideThreshold;
                            ++stats.outsideThreshold;

                            continue;
                        }

                        selected.push_back(
                            std::move(refinement)
                        );
                    }

                    stats.refinementTimeMs +=
                        elapsedMs(refineStart);

                    // ------------------------
                    // 6-C. 근접 접근 특성 분석
                    // ------------------------

                    const auto analysisStart = Clock::now();

                    for (const auto& refinement : selected)
                    {
                        const auto tca =
                            refinement.event.getTCA().value();

                        const auto primaryState =
                            primaryPropagator.propagate(tca);

                        const auto secondaryState =
                            secondaryPropagator.propagate(tca);

                        ++stats.geometryEvaluations;

                        auto characteristics =
                            encounterAnalyzer_.analyze(
                                scan,
                                refinement,
                                primaryState,
                                secondaryState,
                                evaluator
                            );

                        if (!characteristics.interval)
                        {
                            throw std::runtime_error(
                                "Missing encounter interval"
                            );
                        }

                        stats.boundaryEvaluations +=
                            characteristics.interval->evaluations;

                        result.encounters.push_back(
                            std::move(characteristics)
                        );

                        ++summary.encounters;
                        ++stats.analyzedEncounters;
                    }

                    stats.characteristicsTimeMs +=
                        elapsedMs(analysisStart);

                    // ------------------------
                    // 6-D. 위성 쌍별 통계
                    // ------------------------

                    if (summary.encounters > 0)
                    {
                        ++stats.pairsWithEncounters;
                    }

                    if (summary.unresolvedCandidates > 0)
                    {
                        ++stats.pairsWithUnresolved;
                    }

                    result.pairs.push_back(summary);

                    ++stats.analyzedPairs;
                }
                catch (const std::exception& error)
                {
                    // 오류가 발생한 위성 쌍을 명확하게 표시
                    throw std::runtime_error(
                        "Pair " +
                        std::to_string(primary.noradId) +
                        " / " +
                        std::to_string(secondary.noradId) +
                        " failed: " +
                        error.what()
                    );
                }
            }
        }

        // --------------------------------
        // 7. 최근접 거리 기준 정렬
        // --------------------------------

        const auto sortStart = Clock::now();

        sortEncounters(result.encounters);

        stats.sortingTimeMs = elapsedMs(sortStart);

        // --------------------------------
        // 8. 전체 통계 일관성 검증
        // --------------------------------

        if (stats.analyzedPairs != stats.totalPairs ||
            result.pairs.size() != stats.totalPairs ||
            result.encounters.size() != stats.analyzedEncounters ||
            result.unresolved.size() != stats.unresolvedCandidates ||
            stats.localMinimumCandidates !=
                stats.outsideThreshold +
                stats.analyzedEncounters +
                stats.unresolvedCandidates ||
            stats.unresolvedCandidates !=
                stats.sampledPlateaus +
                stats.unconvergedSearches)
        {
            throw std::logic_error(
                "Catalog statistics mismatch"
            );
        }

        stats.totalTimeMs = elapsedMs(totalStart);

        return result;
    }
}