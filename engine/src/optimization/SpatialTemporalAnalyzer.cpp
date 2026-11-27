#include "optimization/SpatialTemporalAnalyzer.hpp"

#include "propagation/SGP4Propagator.hpp"

#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"
#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/EncounterAnalyzer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <iterator>
#include <mutex>
#include <set>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        double elapsedMs(Clock::time_point start)
        {
            return std::chrono::duration<
                double, std::milli
            >(Clock::now() - start).count();
        }

        // --------------------------------
        // 1. 위성 쌍별 독립적인 분석 결과
        // --------------------------------

        struct PairTaskResult
        {
            PairConjunctionSummary summary;

            CatalogConjunctionStatistics statistics;

            std::vector<ConjunctionCharacteristics>
                encounters;

            std::vector<RefinementResult> unresolved;

            std::uint64_t directSGP4Calls{0};
        };

        // --------------------------------
        // 2. Guarded / Isolated 실행 정책
        // --------------------------------

        template<class F>
        decltype(auto) executeSGP4(
            bool isolated,
            std::mutex& mutex,
            F&& function
        )
        {
            std::unique_lock<std::mutex> lock(
                mutex,
                std::defer_lock
            );

            if (!isolated)
            {
                lock.lock();
            }

            return std::forward<F>(function)();
        }

        // --------------------------------
        // 3. 단일 위성 쌍 분석
        // --------------------------------

        PairTaskResult analyzePair(
            const CandidatePair& pair,
            const std::vector<OMM>& satellites,
            const SatelliteStateCache& cache,
            const std::vector<SGP4Propagator>& propagators,
            const SpatialTemporalAnalyzerConfig& config,
            std::mutex& sgp4Mutex
        )
        {
            PairTaskResult result;

            auto& summary = result.summary;
            auto& stats = result.statistics;

            const auto i = pair.primaryIndex;
            const auto j = pair.secondaryIndex;

            const auto primary = propagators.at(i);
            const auto secondary = propagators.at(j);

            summary.primaryNoradId =
                satellites.at(i).noradId;

            summary.secondaryNoradId =
                satellites.at(j).noradId;

            const ConjunctionDetector detector(
                config.analysis.search
            );

            const ClosestApproachRefiner refiner(
                config.analysis.search.timeTolerance
            );

            const EncounterAnalyzer encounterAnalyzer(
                config.analysis.search.timeTolerance
            );

            // --------------------------------
            // 4. 공유 읽기 전용 캐시 사용
            // --------------------------------

            const auto coarseStart = Clock::now();

            const auto primaryStates =
                cache.getSatelliteStates(i);

            const auto secondaryStates =
                cache.getSatelliteStates(j);

            std::vector<RelativeMotion> samples;

            samples.reserve(cache.getSampleCount());

            for (std::size_t t = 0;
                 t < cache.getSampleCount();
                 ++t)
            {
                samples.push_back(
                    RelativeMotionCalculator::calculate(
                        primaryStates[t],
                        secondaryStates[t]
                    )
                );
            }

            const auto scan =
                detector.analyzeSamples(
                    std::move(samples)
                );

            summary.samples =
                scan.getSampleCount();

            summary.coarseMinimumDistanceKm =
                scan.getMinimum().distance;

            summary.localMinimumCandidates =
                scan.localMinima.size();

            stats.coarseEvaluations =
                scan.getSampleCount();

            stats.localMinimumCandidates =
                scan.localMinima.size();

            stats.coarseTimeMs =
                elapsedMs(coarseStart);

            // --------------------------------
            // 5. 임의 시각의 직접 SGP4 평가
            // --------------------------------

            const auto evaluate =
                [&](const TimeUtils::TimePoint& time)
                {
                    const auto motion =
                        executeSGP4(
                            config.isolatedSGP4,
                            sgp4Mutex,
                            [&]
                            {
                                return
                                    RelativeMotionCalculator
                                        ::evaluate(
                                            primary,
                                            secondary,
                                            time
                                        );
                            }
                        );

                    result.directSGP4Calls += 2;

                    return motion;
                };

            // --------------------------------
            // 6. Local Minimum별 정밀 탐색
            // --------------------------------

            for (const auto& candidate : scan.localMinima)
            {
                const auto refinementStart =
                    Clock::now();

                auto refinement =
                    refiner.refine(
                        scan,
                        candidate,
                        evaluate,
                        config.analysis.method
                    );

                refinement.event.primaryName =
                    satellites[i].name;

                refinement.event.secondaryName =
                    satellites[j].name;

                stats.refinementEvaluations +=
                    refinement.evaluations;

                if (refinement.usedFallback)
                {
                    ++stats.fallbackCount;
                }

                stats.refinementTimeMs +=
                    elapsedMs(refinementStart);

                // --------------------------------
                // 7. 미해결 후보 처리
                // --------------------------------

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

                // 거리 기준 밖에 있는 정밀 최솟값
                if (!refinement.event.isWithinThreshold())
                {
                    ++summary.outsideThreshold;
                    ++stats.outsideThreshold;

                    continue;
                }

                // --------------------------------
                // 8. TCA 시각의 기하학 계산
                // --------------------------------

                const auto characteristicsStart =
                    Clock::now();

                const auto tca =
                    refinement.event.getTCA();

                if (!tca)
                {
                    throw std::logic_error(
                        "Converged refinement has no TCA"
                    );
                }

                const auto statesAtTCA =
                    executeSGP4(
                        config.isolatedSGP4,
                        sgp4Mutex,
                        [&]
                        {
                            return std::pair{
                                primary.propagate(*tca),
                                secondary.propagate(*tca)
                            };
                        }
                    );

                result.directSGP4Calls += 2;
                ++stats.geometryEvaluations;

                auto encounter =
                    encounterAnalyzer.analyze(
                        scan,
                        refinement,
                        statesAtTCA.first,
                        statesAtTCA.second,
                        evaluate
                    );

                if (!encounter.interval)
                {
                    throw std::logic_error(
                        "Encounter interval missing"
                    );
                }

                stats.boundaryEvaluations +=
                    encounter.interval->evaluations;

                ++summary.encounters;
                ++stats.analyzedEncounters;

                result.encounters.push_back(
                    std::move(encounter)
                );

                stats.characteristicsTimeMs +=
                    elapsedMs(characteristicsStart);
            }

            stats.analyzedPairs = 1;

            stats.pairsWithEncounters =
                summary.encounters > 0 ? 1 : 0;

            stats.pairsWithUnresolved =
                summary.unresolvedCandidates > 0 ? 1 : 0;

            return result;
        }

        // --------------------------------
        // 9. Main Thread의 결과 병합
        // --------------------------------

        void mergePair(
            SpatialTemporalAnalysisResult& result,
            PairTaskResult&& pair
        )
        {
            auto& catalog = result.catalog;
            auto& s = catalog.statistics;

            const auto& p = pair.statistics;

            s.analyzedPairs += p.analyzedPairs;

            s.pairsWithEncounters +=
                p.pairsWithEncounters;

            s.pairsWithUnresolved +=
                p.pairsWithUnresolved;

            s.localMinimumCandidates +=
                p.localMinimumCandidates;

            s.outsideThreshold +=
                p.outsideThreshold;

            s.unresolvedCandidates +=
                p.unresolvedCandidates;

            s.analyzedEncounters +=
                p.analyzedEncounters;

            s.sampledPlateaus +=
                p.sampledPlateaus;

            s.unconvergedSearches +=
                p.unconvergedSearches;

            s.fallbackCount +=
                p.fallbackCount;

            s.coarseEvaluations +=
                p.coarseEvaluations;

            s.refinementEvaluations +=
                p.refinementEvaluations;

            s.geometryEvaluations +=
                p.geometryEvaluations;

            s.boundaryEvaluations +=
                p.boundaryEvaluations;

            // 개별 작업의 누적 경과 시간.
            // 전체 벽시계 실행 시간과는 다른 지표.
            s.coarseTimeMs += p.coarseTimeMs;

            s.refinementTimeMs +=
                p.refinementTimeMs;

            s.characteristicsTimeMs +=
                p.characteristicsTimeMs;

            result.directSGP4Calls +=
                pair.directSGP4Calls;

            catalog.pairs.push_back(
                std::move(pair.summary)
            );

            catalog.encounters.insert(
                catalog.encounters.end(),
                std::make_move_iterator(
                    pair.encounters.begin()
                ),
                std::make_move_iterator(
                    pair.encounters.end()
                )
            );

            catalog.unresolved.insert(
                catalog.unresolved.end(),
                std::make_move_iterator(
                    pair.unresolved.begin()
                ),
                std::make_move_iterator(
                    pair.unresolved.end()
                )
            );
        }

        std::pair<int, int> canonical(
            int a, int b
        )
        {
            return {
                std::min(a, b),
                std::max(a, b)
            };
        }
    }

    // --------------------------------
    // 10. 결과 통계
    // --------------------------------

    std::uint64_t
    SpatialTemporalAnalysisResult::getActualSGP4Calls()
        const
    {
        return
            cacheStatistics.sgp4Evaluations +
            directSGP4Calls;
    }

    bool
    SpatialTemporalAnalysisResult::isFullCoverage() const
    {
        return screening.pruned.empty();
    }

    bool
    SpatialTemporalAudit::matchesAnalyzedResults() const
    {
        return
            unexpectedDifferences == 0 &&
            missingPrunedSummaries ==
                expectedMissingSummaries &&
            encounterDetailsMatch &&
            accountingValid;
    }

    bool SpatialTemporalAudit::passes() const
    {
        return
            matchesAnalyzedResults() &&
            missingPrunedUnresolved == 0;
    }

    // --------------------------------
    // 11. 분석기 생성자
    // --------------------------------

    SpatialTemporalAnalyzer::SpatialTemporalAnalyzer(
        const SpatialTemporalAnalyzerConfig& config
    )
        : config_(config)
    {
        if (config_.workerCount == 0 ||
            config_.workerCount >
                ThreadPool::MaxWorkers ||
            config_.maxPayloadBytes == 0 ||
            config_.analysis.maxSatellites < 2 ||
            config_.analysis.maxSatellites > 1000)
        {
            throw std::invalid_argument(
                "Invalid analyzer configuration"
            );
        }

        const auto step =
            config_.analysis.search.stepSeconds;

        if (!std::isfinite(step) ||
            step <= 0.0 ||
            std::floor(step) != step)
        {
            throw std::invalid_argument(
                "Step must be a positive integer"
            );
        }

        if (config_.analysis.method !=
                RefinementMethod::Bisection &&
            config_.analysis.method !=
                RefinementMethod::TernarySearch)
        {
            throw std::invalid_argument(
                "Unsupported refinement method"
            );
        }

        // 기존 클래스 생성자를 이용한 설정 검증.
        const ConjunctionDetector detector(
            config_.analysis.search
        );

        const ClosestApproachRefiner refiner(
            config_.analysis.search.timeTolerance
        );

        const SpatialTemporalScreener screener(
            config_.screening
        );

        (void)detector;
        (void)refiner;
        (void)screener;
    }

    const SpatialTemporalAnalyzerConfig&
    SpatialTemporalAnalyzer::getConfig() const
    {
        return config_;
    }

    // --------------------------------
    // 12. 전체 통합 분석
    // --------------------------------

    SpatialTemporalAnalysisResult
    SpatialTemporalAnalyzer::analyze(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        if (satellites.size() < 2 ||
            satellites.size() >
                config_.analysis.maxSatellites ||
            start >= end)
        {
            throw std::invalid_argument(
                "Invalid catalog or search interval"
            );
        }

        const auto totalStart = Clock::now();

        SpatialTemporalAnalysisResult result;

        auto& catalog = result.catalog;
        auto& stats = catalog.statistics;

        catalog.searchStart = start;
        catalog.searchEnd = end;
        catalog.config = config_.analysis;

        stats.totalSatellites =
            satellites.size();

        stats.totalPairs =
            AllPairsAnalyzer::calculatePairCount(
                satellites.size()
            );

        // --------------------------------
        // 13. Satellite State Cache
        // --------------------------------

        SatelliteStateCacheConfig cacheConfig;

        cacheConfig.stepSeconds =
            config_.analysis.search.stepSeconds;

        cacheConfig.maxSatellites =
            config_.analysis.maxSatellites;

        cacheConfig.maxSamples =
            config_.analysis.search.maxSamples;

        cacheConfig.maxPayloadBytes =
            config_.maxPayloadBytes;

        const SatelliteStateCache cache(
            satellites,
            start,
            end,
            cacheConfig
        );

        result.cacheStatistics =
            cache.getStatistics();

        // --------------------------------
        // 14. 공간·시간 후보 선별
        // --------------------------------

        const SpatialTemporalScreener screener(
            config_.screening
        );

        result.screening = screener.screen(
            cache,
            config_.analysis.search
                .screeningThresholdKm
        );

        catalog.pairs.reserve(
            result.screening.candidates.size()
        );

        // --------------------------------
        // 15. SGP4 기본 객체 순차 초기화
        // --------------------------------

        const auto initializationStart =
            Clock::now();

        std::vector<SGP4Propagator> propagators;

        // 후보가 없다면 정밀 탐색용 전파기는
        // 초기화하지 않아도 됨.
        if (!result.screening.candidates.empty())
        {
            propagators.reserve(satellites.size());

            for (const auto& satellite : satellites)
            {
                SGP4Propagator propagator;

                propagator.initialize(satellite);

                propagators.push_back(
                    std::move(propagator)
                );
            }
        }

        stats.initializationTimeMs =
            elapsedMs(initializationStart);

        // Pool보다 먼저 선언하여 참조 객체가
        // Worker보다 먼저 소멸하지 않도록 함.
        std::mutex sgp4Mutex;

        if (!result.screening.candidates.empty())
        {
            // --------------------------------
            // 16. ThreadPool 생성
            // --------------------------------

            const auto poolStart = Clock::now();

            ThreadPool pool(config_.workerCount);

            result.poolConstructionMs =
                elapsedMs(poolStart);

            const auto pairStart = Clock::now();

            std::vector<
                std::future<PairTaskResult>
            > futures;

            futures.reserve(
                result.screening.candidates.size()
            );

            // --------------------------------
            // 17. 후보 위성 쌍만 작업 제출
            // --------------------------------

            for (const auto& pair :
                 result.screening.candidates)
            {
                futures.push_back(
                    pool.submit(
                        [&, pair]
                        {
                            return analyzePair(
                                pair,
                                satellites,
                                cache,
                                propagators,
                                config_,
                                sgp4Mutex
                            );
                        }
                    )
                );
            }

            // 작업 완료 순서와 무관하게
            // 제출 순서대로 결과를 병합.
            for (auto& future : futures)
            {
                mergePair(
                    result,
                    future.get()
                );
            }

            pool.waitIdle();

            result.pairPhaseWallMs =
                elapsedMs(pairStart);

            const auto shutdownStart =
                Clock::now();

            pool.shutdown();

            result.poolShutdownMs =
                elapsedMs(shutdownStart);

            result.pool =
                pool.getStatistics();
        }
        else
        {
            result.pool.accepting = false;
        }

        // --------------------------------
        // 18. 정렬 및 최종 검증
        // --------------------------------

        const auto sortingStart =
            Clock::now();

        AllPairsAnalyzer::sortEncounters(
            catalog.encounters
        );

        stats.sortingTimeMs =
            elapsedMs(sortingStart);

        result.totalWallMs =
            elapsedMs(totalStart);

        stats.totalTimeMs =
            result.totalWallMs;

        if (!validateAccounting(result))
        {
            throw std::logic_error(
                "Spatial-temporal accounting mismatch"
            );
        }

        return result;
    }

    // --------------------------------
    // 19. 작업량 검증
    // --------------------------------

    bool SpatialTemporalAnalyzer::validateAccounting(
        const SpatialTemporalAnalysisResult& result
    )
    {
        const auto& catalog = result.catalog;
        const auto& stats = catalog.statistics;
        const auto& screen = result.screening;
        const auto& s = screen.statistics;

        const std::uint64_t expectedDirect =
            2ULL * (
                stats.refinementEvaluations +
                stats.geometryEvaluations +
                stats.boundaryEvaluations
            );

        std::set<CandidatePair> uniquePairs;

        for (const auto& pair : screen.candidates)
        {
            if (pair.primaryIndex >=
                    pair.secondaryIndex ||
                pair.secondaryIndex >=
                    stats.totalSatellites ||
                !uniquePairs.insert(pair).second)
            {
                return false;
            }
        }

        for (const auto& pair : screen.pruned)
        {
            if (pair.primaryIndex >=
                    pair.secondaryIndex ||
                pair.secondaryIndex >=
                    stats.totalSatellites ||
                !uniquePairs.insert(pair).second)
            {
                return false;
            }
        }

        return
            s.totalPairs == stats.totalPairs &&

            uniquePairs.size() == stats.totalPairs &&

            s.candidatePairs ==
                screen.candidates.size() &&

            s.prunedPairs ==
                screen.pruned.size() &&

            stats.analyzedPairs ==
                s.candidatePairs &&

            catalog.pairs.size() ==
                s.candidatePairs &&

            stats.coarseEvaluations ==
                static_cast<std::uint64_t>(
                    s.candidatePairs
                ) *
                result.cacheStatistics.sampleCount &&

            result.cacheStatistics.satelliteCount ==
                stats.totalSatellites &&

            result.cacheStatistics.sgp4Evaluations ==
                result.cacheStatistics.stateCount &&

            result.directSGP4Calls ==
                expectedDirect &&

            stats.localMinimumCandidates ==
                stats.outsideThreshold +
                stats.unresolvedCandidates +
                stats.analyzedEncounters &&

            stats.unresolvedCandidates ==
                stats.sampledPlateaus +
                stats.unconvergedSearches &&

            catalog.encounters.size() ==
                stats.analyzedEncounters &&

            catalog.unresolved.size() ==
                stats.unresolvedCandidates &&

            result.pool.submitted ==
                s.candidatePairs &&

            result.pool.completed ==
                s.candidatePairs &&

            result.pool.active == 0 &&

            result.pool.queued == 0 &&

            !result.pool.accepting;
    }

    // --------------------------------
    // 20. 기존 All-Pairs 결과와 검증
    // --------------------------------

    SpatialTemporalAudit SpatialTemporalAnalyzer::audit(
        const BenchmarkCase& baseline,
        const BenchmarkCase& screened,
        const SpatialTemporalAnalysisResult& result,
        const std::vector<OMM>& satellites
    )
    {
        SpatialTemporalAudit audit;

        std::set<std::pair<int, int>> prunedIds;

        for (const auto& pair :
             result.screening.pruned)
        {
            prunedIds.insert(
                canonical(
                    satellites.at(
                        pair.primaryIndex
                    ).noradId,
                    satellites.at(
                        pair.secondaryIndex
                    ).noradId
                )
            );
        }

        audit.expectedMissingSummaries =
            prunedIds.size();

        // 기존 Step 22 비교기 사용.
        // 비교 허용 오차를 모두 0으로 설정.
        audit.comparison =
            ConjunctionBenchmark::compare(
                baseline,
                screened,
                {0.0, 0.0, 0.0}
            );

        for (const auto& row :
             audit.comparison.rows)
        {
            if (row.status == "MATCH")
            {
                continue;
            }

            if (row.status == "LEFT_ONLY" &&
                row.left &&
                prunedIds.contains(
                    canonical(
                        row.left->primaryId,
                        row.left->secondaryId
                    )
                ))
            {
                if (row.left->kind == "pair_summary")
                {
                    ++audit.missingPrunedSummaries;
                    continue;
                }

                if (row.left->kind == "unresolved")
                {
                    ++audit.missingPrunedUnresolved;
                    continue;
                }
            }

            // Raw, merged의 누락은 허용하지 않음.
            // 후보 쌍의 미해결 결과 및 요약 차이도 실패.
            ++audit.unexpectedDifferences;
        }

        audit.encounterDetailsMatch =
            CachedAllPairsAnalyzer::sameEncounterDetails(
                baseline.catalog,
                screened.catalog
            );

        audit.accountingValid =
            validateAccounting(result);

        return audit;
    }
}