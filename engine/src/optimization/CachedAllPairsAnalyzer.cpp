#include "optimization/CachedAllPairsAnalyzer.hpp"
#include "optimization/SatelliteStateCache.hpp"

#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"
#include "conjunction/EncounterAnalyzer.hpp"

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

        // 벡터 성분별 정확한 일치 검사
        bool sameVector(
            const Vector3& a,
            const Vector3& b
        )
        {
            return a.getX() == b.getX() &&
                   a.getY() == b.getY() &&
                   a.getZ() == b.getZ();
        }

        bool sameMotion(
            const RelativeMotion& a,
            const RelativeMotion& b
        )
        {
            return
                a.primaryNoradId == b.primaryNoradId &&
                a.secondaryNoradId == b.secondaryNoradId &&
                a.timestamp == b.timestamp &&
                a.distance == b.distance &&
                a.relativeSpeed == b.relativeSpeed &&
                a.rangeRate == b.rangeRate &&
                a.motionState == b.motionState &&
                sameVector(
                    a.relativePosition,
                    b.relativePosition
                ) &&
                sameVector(
                    a.relativeVelocity,
                    b.relativeVelocity
                );
        }

        bool sameInterval(
            const EncounterInterval& a,
            const EncounterInterval& b
        )
        {
            return
                a.entryTime == b.entryTime &&
                a.exitTime == b.exitTime &&
                a.clippedAtStart == b.clippedAtStart &&
                a.clippedAtEnd == b.clippedAtEnd &&
                a.entryUncertaintySeconds ==
                    b.entryUncertaintySeconds &&
                a.exitUncertaintySeconds ==
                    b.exitUncertaintySeconds &&
                a.evaluations == b.evaluations;
        }

        bool sameGeometry(
            const EncounterGeometry& a,
            const EncounterGeometry& b
        )
        {
            return
                sameMotion(a.motion, b.motion) &&

                sameVector(
                    a.frame.radial,
                    b.frame.radial
                ) &&

                sameVector(
                    a.frame.transverse,
                    b.frame.transverse
                ) &&

                sameVector(
                    a.frame.normal,
                    b.frame.normal
                ) &&

                sameVector(
                    a.relativePositionRTN,
                    b.relativePositionRTN
                ) &&

                sameVector(
                    a.relativeVelocityRTN,
                    b.relativeVelocityRTN
                ) &&

                a.encounterAngleDeg ==
                    b.encounterAngleDeg &&

                a.primarySpeed ==
                    b.primarySpeed &&

                a.secondarySpeed ==
                    b.secondarySpeed;
        }
    }

    // --------------------------------
    // 1. 생성자
    // --------------------------------

    CachedAllPairsAnalyzer::CachedAllPairsAnalyzer(
        const AllPairsConfig& config,
        std::size_t maxPayloadBytes
    )
        : config_(config),
          maxPayloadBytes_(maxPayloadBytes)
    {
        if (config_.maxSatellites < 2)
        {
            throw std::invalid_argument(
                "Invalid satellite count limit"
            );
        }

        if (maxPayloadBytes_ == 0)
        {
            throw std::invalid_argument(
                "Invalid cache memory limit"
            );
        }

        if (!std::isfinite(config_.search.stepSeconds) ||
            config_.search.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid time step"
            );
        }

        // 이번 단계에서는 정수 초 시간 간격만 지원
        // 소수 초 시간 격자 호환성은 별도 검증 필요
        if (std::floor(config_.search.stepSeconds) !=
            config_.search.stepSeconds)
        {
            throw std::invalid_argument(
                "Cached analysis requires integer-second step"
            );
        }

        if (config_.method != RefinementMethod::TernarySearch &&
            config_.method != RefinementMethod::Bisection)
        {
            throw std::invalid_argument(
                "Unsupported refinement method"
            );
        }
    }

    const AllPairsConfig&
    CachedAllPairsAnalyzer::getConfig() const
    {
        return config_;
    }

    // --------------------------------
    // 2. 전체 위성 쌍 분석
    // --------------------------------

    CachedAllPairsResult CachedAllPairsAnalyzer::analyze(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        const auto totalStart = Clock::now();

        if (satellites.size() < 2)
        {
            throw std::invalid_argument(
                "At least two satellites are required"
            );
        }

        if (satellites.size() > config_.maxSatellites)
        {
            throw std::invalid_argument(
                "Maximum satellite count exceeded"
            );
        }

        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid analysis interval"
            );
        }

        // 기존 분석 컴포넌트 재사용
        const ConjunctionDetector detector(
            config_.search
        );

        const ClosestApproachRefiner refiner(
            config_.search.timeTolerance
        );

        const EncounterAnalyzer encounterAnalyzer(
            config_.search.timeTolerance
        );

        CachedAllPairsResult result;

        auto& catalog = result.catalog;
        auto& stats = catalog.statistics;

        catalog.searchStart = start;
        catalog.searchEnd = end;
        catalog.config = config_;

        stats.totalSatellites =
            satellites.size();

        stats.totalPairs =
            AllPairsAnalyzer::calculatePairCount(
                satellites.size()
            );

        catalog.pairs.reserve(
            stats.totalPairs
        );

        // --------------------------------
        // 3. 위성 상태 캐시 구축
        // --------------------------------

        SatelliteStateCacheConfig cacheConfig;

        cacheConfig.stepSeconds =
            config_.search.stepSeconds;

        cacheConfig.maxSatellites =
            config_.maxSatellites;

        cacheConfig.maxSamples =
            config_.search.maxSamples;

        cacheConfig.maxPayloadBytes =
            maxPayloadBytes_;

        const SatelliteStateCache cache(
            satellites,
            start,
            end,
            cacheConfig
        );

        result.cacheStatistics =
            cache.getStatistics();

        // --------------------------------
        // 4. 정밀 탐색용 SGP4 초기화
        // --------------------------------

        const auto initializationStart =
            Clock::now();

        std::vector<SGP4Propagator> propagators;

        propagators.reserve(
            satellites.size()
        );

        for (const auto& satellite : satellites)
        {
            propagators.emplace_back();

            propagators.back().initialize(
                satellite
            );
        }

        stats.initializationTimeMs =
            elapsedMs(initializationStart);

        // --------------------------------
        // 5. 전체 위성 쌍 순회
        // --------------------------------

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            const auto primaryStates =
                cache.getSatelliteStates(i);

            for (std::size_t j = i + 1;
                 j < satellites.size();
                 ++j)
            {
                const auto secondaryStates =
                    cache.getSatelliteStates(j);

                PairConjunctionSummary pair;

                pair.primaryNoradId =
                    satellites[i].noradId;

                pair.secondaryNoradId =
                    satellites[j].noradId;

                // --------------------------------
                // 6. 캐시 기반 Coarse Sampling
                // --------------------------------

                const auto coarseStart =
                    Clock::now();

                std::vector<RelativeMotion> samples;

                samples.reserve(
                    cache.getSampleCount()
                );

                for (std::size_t k = 0;
                     k < cache.getSampleCount();
                     ++k)
                {
                    // SGP4 호출 대신
                    // 이미 계산된 위성 상태 재사용
                    samples.push_back(
                        RelativeMotionCalculator::calculate(
                            primaryStates[k],
                            secondaryStates[k]
                        )
                    );
                }

                // 기존 지역 최솟값 및
                // Screening Window 검출 로직 재사용
                const auto scan =
                    detector.analyzeSamples(samples);

                stats.coarseTimeMs +=
                    elapsedMs(coarseStart);

                stats.coarseEvaluations +=
                    scan.samples.size();

                stats.localMinimumCandidates +=
                    scan.localMinima.size();

                pair.samples =
                    scan.samples.size();

                pair.localMinimumCandidates =
                    scan.localMinima.size();

                pair.coarseMinimumDistanceKm =
                    scan.getMinimum().distance;

                // --------------------------------
                // 7. 임의 시각 직접 평가 함수
                // --------------------------------

                // TCA 정밀 탐색이나 경계 탐색에서는
                // 캐시 시간 격자 외의 시각을 계산할 수 있음
                const auto evaluate =
                    [&](const TimeUtils::TimePoint& timestamp)
                    {
                        const auto motion =
                            RelativeMotionCalculator::evaluate(
                                propagators[i],
                                propagators[j],
                                timestamp
                            );

                        result.directSGP4Calls += 2;

                        return motion;
                    };

                // --------------------------------
                // 8. 모든 지역 최솟값 정밀 탐색
                // --------------------------------

                for (const auto& candidate :
                     scan.localMinima)
                {
                    const auto refinementStart =
                        Clock::now();

                    auto refinement =
                        refiner.refine(
                            scan,
                            candidate,
                            evaluate,
                            config_.method
                        );

                    // 이름 정보 보존
                    refinement.event.primaryName =
                        satellites[i].name;

                    refinement.event.secondaryName =
                        satellites[j].name;

                    stats.refinementTimeMs +=
                        elapsedMs(refinementStart);

                    stats.refinementEvaluations +=
                        refinement.evaluations;

                    if (refinement.usedFallback)
                    {
                        ++stats.fallbackCount;
                    }

                    // --------------------------------
                    // 9. 미해결 후보 관리
                    // --------------------------------

                    if (!refinement.converged ||
                        !refinement.event.refined)
                    {
                        if (refinement.method ==
                            RefinementMethod::SampledPlateau)
                        {
                            ++stats.sampledPlateaus;
                        }
                        else
                        {
                            ++stats.unconvergedSearches;
                        }

                        ++stats.unresolvedCandidates;
                        ++pair.unresolvedCandidates;

                        catalog.unresolved.push_back(
                            std::move(refinement)
                        );

                        continue;
                    }

                    // --------------------------------
                    // 10. 거리 기준 검사
                    // --------------------------------

                    if (!refinement.event.isWithinThreshold())
                    {
                        ++stats.outsideThreshold;
                        ++pair.outsideThreshold;

                        continue;
                    }

                    // --------------------------------
                    // 11. TCA 시각 상태 직접 계산
                    // --------------------------------

                    const auto geometryStart =
                        Clock::now();

                    const auto tca =
                        refinement.event.getTCA();

                    if (!tca.has_value())
                    {
                        throw std::logic_error(
                            "Resolved event has no TCA"
                        );
                    }

                    const auto primaryAtTCA =
                        propagators[i].propagate(
                            *tca
                        );

                    ++result.directSGP4Calls;

                    const auto secondaryAtTCA =
                        propagators[j].propagate(
                            *tca
                        );

                    ++result.directSGP4Calls;

                    ++stats.geometryEvaluations;

                    // --------------------------------
                    // 12. RTN 및 근접 구간 분석
                    // --------------------------------

                    auto characteristics =
                        encounterAnalyzer.analyze(
                            scan,
                            refinement,
                            primaryAtTCA,
                            secondaryAtTCA,
                            evaluate
                        );

                    if (!characteristics.interval.has_value())
                    {
                        throw std::logic_error(
                            "Resolved encounter has no interval"
                        );
                    }

                    stats.boundaryEvaluations +=
                        characteristics.interval->evaluations;

                    ++stats.analyzedEncounters;
                    ++pair.encounters;

                    catalog.encounters.push_back(
                        std::move(characteristics)
                    );

                    stats.characteristicsTimeMs +=
                        elapsedMs(geometryStart);
                }

                // --------------------------------
                // 13. 위성 쌍 통계 저장
                // --------------------------------

                if (pair.encounters > 0)
                {
                    ++stats.pairsWithEncounters;
                }

                if (pair.unresolvedCandidates > 0)
                {
                    ++stats.pairsWithUnresolved;
                }

                catalog.pairs.push_back(pair);

                ++stats.analyzedPairs;
            }
        }

        // --------------------------------
        // 14. 기존 이벤트 정렬 로직 재사용
        // --------------------------------

        const auto sortingStart =
            Clock::now();

        AllPairsAnalyzer::sortEncounters(
            catalog.encounters
        );

        stats.sortingTimeMs =
            elapsedMs(sortingStart);

        // --------------------------------
        // 15. 결과 통계 검증
        // --------------------------------

        if (stats.analyzedPairs !=
                stats.totalPairs ||

            stats.analyzedEncounters !=
                catalog.encounters.size() ||

            stats.unresolvedCandidates !=
                catalog.unresolved.size() ||

            stats.localMinimumCandidates !=
                stats.outsideThreshold +
                stats.unresolvedCandidates +
                stats.analyzedEncounters)
        {
            throw std::logic_error(
                "Cached catalog statistics mismatch"
            );
        }

        if (!validateAccounting(result))
        {
            throw std::logic_error(
                "Cached SGP4 accounting mismatch"
            );
        }

        stats.totalTimeMs =
            elapsedMs(totalStart);

        return result;
    }

    // --------------------------------
    // 16. 기존 알고리즘 평가량 비교
    // --------------------------------

    bool CachedAllPairsAnalyzer::sameWorkCounts(
        const CatalogConjunctionStatistics& a,
        const CatalogConjunctionStatistics& b
    )
    {
        return
            a.totalSatellites ==
                b.totalSatellites &&

            a.totalPairs ==
                b.totalPairs &&

            a.analyzedPairs ==
                b.analyzedPairs &&

            a.pairsWithEncounters ==
                b.pairsWithEncounters &&

            a.pairsWithUnresolved ==
                b.pairsWithUnresolved &&

            a.localMinimumCandidates ==
                b.localMinimumCandidates &&

            a.outsideThreshold ==
                b.outsideThreshold &&

            a.unresolvedCandidates ==
                b.unresolvedCandidates &&

            a.analyzedEncounters ==
                b.analyzedEncounters &&

            a.sampledPlateaus ==
                b.sampledPlateaus &&

            a.unconvergedSearches ==
                b.unconvergedSearches &&

            a.fallbackCount ==
                b.fallbackCount &&

            a.coarseEvaluations ==
                b.coarseEvaluations &&

            a.refinementEvaluations ==
                b.refinementEvaluations &&

            a.geometryEvaluations ==
                b.geometryEvaluations &&

            a.boundaryEvaluations ==
                b.boundaryEvaluations;
    }

    // --------------------------------
    // 17. 원본 이벤트 상세 정보 검증
    // --------------------------------

    bool CachedAllPairsAnalyzer::sameEncounterDetails(
        const CatalogConjunctionResult& a,
        const CatalogConjunctionResult& b
    )
    {
        if (a.encounters.size() != b.encounters.size())
        {
            return false;
        }

        for (std::size_t i = 0;
             i < a.encounters.size();
             ++i)
        {
            const auto& left = a.encounters[i];
            const auto& right = b.encounters[i];

            if (
                left.event.primaryNoradId !=
                    right.event.primaryNoradId ||

                left.event.secondaryNoradId !=
                    right.event.secondaryNoradId ||

                left.event.primaryName !=
                    right.event.primaryName ||

                left.event.secondaryName !=
                    right.event.secondaryName ||

                left.event.searchStart !=
                    right.event.searchStart ||

                left.event.searchEnd !=
                    right.event.searchEnd ||

                left.event.screeningThresholdKm !=
                    right.event.screeningThresholdKm ||

                left.event.minimumAtBoundary !=
                    right.event.minimumAtBoundary ||

                left.event.refined !=
                    right.event.refined
            )
            {
                return false;
            }

            if (!left.event.closestApproach ||
                !right.event.closestApproach ||
                !left.interval ||
                !right.interval)
            {
                return false;
            }

            if (!sameMotion(
                    *left.event.closestApproach,
                    *right.event.closestApproach
                ))
            {
                return false;
            }

            if (!sameGeometry(
                    left.geometry,
                    right.geometry
                ))
            {
                return false;
            }

            if (!sameInterval(
                    *left.interval,
                    *right.interval
                ))
            {
                return false;
            }
        }

        return true;
    }

    // --------------------------------
    // 18. 실제 SGP4 호출량 검증
    // --------------------------------

    bool CachedAllPairsAnalyzer::validateAccounting(
        const CachedAllPairsResult& result
    )
    {
        const auto& stats =
            result.catalog.statistics;

        const auto& cache =
            result.cacheStatistics;

        const std::uint64_t expectedCoarsePairs =
            static_cast<std::uint64_t>(
                stats.totalPairs
            ) *
            static_cast<std::uint64_t>(
                cache.sampleCount
            );

        const std::uint64_t expectedDirectCalls =
            2ULL * (
                stats.refinementEvaluations +
                stats.geometryEvaluations +
                stats.boundaryEvaluations
            );

        return
            cache.satelliteCount ==
                stats.totalSatellites &&

            cache.sgp4Evaluations ==
                cache.stateCount &&

            stats.coarseEvaluations ==
                expectedCoarsePairs &&

            result.directSGP4Calls ==
                expectedDirectCalls &&

            result.getActualSGP4Calls() <=
                result.getEquivalentUncachedCalls() &&

            result.getEliminatedSGP4Calls() ==
                2ULL * stats.coarseEvaluations -
                cache.sgp4Evaluations;
    }
}