#include "optimization/ParallelAllPairsAnalyzer.hpp"
#include "optimization/SatelliteStateCache.hpp"

#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"
#include "conjunction/EncounterAnalyzer.hpp"

#include <chrono>
#include <future>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        // Guarded 모드의 SGP4 호출 보호
        std::mutex sgp4Mutex;

        double elapsedMs(Clock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();
        }

        // --------------------------------
        // 1. SGP4 동시성 정책 적용
        // --------------------------------

        template<class F>
        decltype(auto) callSGP4(
            SGP4Concurrency concurrency,
            F&& function
        )
        {
            std::unique_lock<std::mutex> lock(
                sgp4Mutex,
                std::defer_lock
            );

            if (concurrency == SGP4Concurrency::Guarded)
            {
                lock.lock();
            }

            return std::forward<F>(function)();
        }

        // --------------------------------
        // 2. 위성 쌍별 독립적인 결과
        // --------------------------------

        struct PairTaskResult
        {
            PairConjunctionSummary summary;

            CatalogConjunctionStatistics statistics;

            std::vector<ConjunctionCharacteristics>
                encounters;

            std::vector<RefinementResult>
                unresolved;

            std::uint64_t directSGP4Calls{0};

            double taskMs{0.0};
        };

        // --------------------------------
        // 3. 단일 위성 쌍 분석
        // --------------------------------

        PairTaskResult analyzePair(
            const std::vector<OMM>& satellites,
            const SatelliteStateCache& cache,
            const SGP4Propagator& primaryBase,
            const SGP4Propagator& secondaryBase,
            std::size_t i,
            std::size_t j,
            const ParallelAllPairsConfig& config
        )
        {
            const auto taskStart = Clock::now();

            PairTaskResult result;

            auto& pair = result.summary;
            auto& stats = result.statistics;

            // 각 작업에서 독립적인 계산기 사용
            SGP4Propagator primary = primaryBase;
            SGP4Propagator secondary = secondaryBase;

            const ConjunctionDetector detector(
                config.analysis.search
            );

            const ClosestApproachRefiner refiner(
                config.analysis.search.timeTolerance
            );

            const EncounterAnalyzer encounterAnalyzer(
                config.analysis.search.timeTolerance
            );

            pair.primaryNoradId = satellites[i].noradId;
            pair.secondaryNoradId = satellites[j].noradId;

            // --------------------------------
            // 4. 공유 캐시 조회
            // --------------------------------

            const auto coarseStart = Clock::now();

            const auto primaryStates =
                cache.getSatelliteStates(i);

            const auto secondaryStates =
                cache.getSatelliteStates(j);

            std::vector<RelativeMotion> samples;

            samples.reserve(cache.getSampleCount());

            for (std::size_t k = 0;
                 k < cache.getSampleCount();
                 ++k)
            {
                samples.push_back(
                    RelativeMotionCalculator::calculate(
                        primaryStates[k],
                        secondaryStates[k]
                    )
                );
            }

            const auto scan =
                detector.analyzeSamples(
                    std::move(samples)
                );

            stats.coarseTimeMs =
                elapsedMs(coarseStart);

            stats.coarseEvaluations =
                scan.samples.size();

            stats.localMinimumCandidates =
                scan.localMinima.size();

            pair.samples =
                scan.samples.size();

            pair.localMinimumCandidates =
                scan.localMinima.size();

            pair.coarseMinimumDistanceKm =
                scan.getMinimum().distance;

            // --------------------------------
            // 5. 임의 시각의 직접 계산
            // --------------------------------

            const auto evaluate =
                [&](const TimeUtils::TimePoint& timestamp)
                {
                    const auto motion = callSGP4(
                        config.concurrency,
                        [&]
                        {
                            return RelativeMotionCalculator::evaluate(
                                primary,
                                secondary,
                                timestamp
                            );
                        }
                    );

                    result.directSGP4Calls += 2;

                    return motion;
                };

            // --------------------------------
            // 6. 지역 최솟값 정밀 탐색
            // --------------------------------

            for (const auto& candidate : scan.localMinima)
            {
                const auto refinementStart = Clock::now();

                auto refinement = refiner.refine(
                    scan,
                    candidate,
                    evaluate,
                    config.analysis.method
                );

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
                // 7. 미해결 후보 처리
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

                    result.unresolved.push_back(
                        std::move(refinement)
                    );

                    continue;
                }

                // --------------------------------
                // 8. 거리 기준 검사
                // --------------------------------

                if (!refinement.event.isWithinThreshold())
                {
                    ++stats.outsideThreshold;
                    ++pair.outsideThreshold;

                    continue;
                }

                // --------------------------------
                // 9. TCA 시각 위성 상태 계산
                // --------------------------------

                const auto geometryStart = Clock::now();

                const auto tca =
                    refinement.event.getTCA();

                if (!tca)
                {
                    throw std::logic_error(
                        "Resolved event has no TCA"
                    );
                }

                const auto primaryAtTCA = callSGP4(
                    config.concurrency,
                    [&]
                    {
                        return primary.propagate(*tca);
                    }
                );

                ++result.directSGP4Calls;

                const auto secondaryAtTCA = callSGP4(
                    config.concurrency,
                    [&]
                    {
                        return secondary.propagate(*tca);
                    }
                );

                ++result.directSGP4Calls;

                ++stats.geometryEvaluations;

                // --------------------------------
                // 10. RTN 및 근접 구간 계산
                // --------------------------------

                auto characteristics =
                    encounterAnalyzer.analyze(
                        scan,
                        refinement,
                        primaryAtTCA,
                        secondaryAtTCA,
                        evaluate
                    );

                if (!characteristics.interval)
                {
                    throw std::logic_error(
                        "Resolved encounter has no interval"
                    );
                }

                stats.boundaryEvaluations +=
                    characteristics.interval->evaluations;

                ++stats.analyzedEncounters;
                ++pair.encounters;

                result.encounters.push_back(
                    std::move(characteristics)
                );

                stats.characteristicsTimeMs +=
                    elapsedMs(geometryStart);
            }

            stats.analyzedPairs = 1;

            stats.pairsWithEncounters =
                pair.encounters > 0 ? 1 : 0;

            stats.pairsWithUnresolved =
                pair.unresolvedCandidates > 0 ? 1 : 0;

            result.taskMs =
                elapsedMs(taskStart);

            return result;
        }

        // --------------------------------
        // 11. 작업별 결과를 최종 결과에 합산
        // --------------------------------

        void mergePairResult(
            ParallelAllPairsResult& output,
            PairTaskResult&& pair
        )
        {
            auto& catalog = output.analysis.catalog;

            auto& dst = catalog.statistics;
            const auto& src = pair.statistics;

            dst.analyzedPairs += src.analyzedPairs;

            dst.pairsWithEncounters +=
                src.pairsWithEncounters;

            dst.pairsWithUnresolved +=
                src.pairsWithUnresolved;

            dst.localMinimumCandidates +=
                src.localMinimumCandidates;

            dst.outsideThreshold +=
                src.outsideThreshold;

            dst.unresolvedCandidates +=
                src.unresolvedCandidates;

            dst.analyzedEncounters +=
                src.analyzedEncounters;

            dst.sampledPlateaus +=
                src.sampledPlateaus;

            dst.unconvergedSearches +=
                src.unconvergedSearches;

            dst.fallbackCount +=
                src.fallbackCount;

            dst.coarseEvaluations +=
                src.coarseEvaluations;

            dst.refinementEvaluations +=
                src.refinementEvaluations;

            dst.geometryEvaluations +=
                src.geometryEvaluations;

            dst.boundaryEvaluations +=
                src.boundaryEvaluations;

            // 주의: 병렬 작업별 경과 시간의 합
            // 전체 Wall-Clock Time과 다름
            dst.coarseTimeMs += src.coarseTimeMs;

            dst.refinementTimeMs +=
                src.refinementTimeMs;

            dst.characteristicsTimeMs +=
                src.characteristicsTimeMs;

            output.analysis.directSGP4Calls +=
                pair.directSGP4Calls;

            output.parallel.accumulatedTaskMs +=
                pair.taskMs;

            catalog.pairs.push_back(pair.summary);

            // 복사 대신 이동으로 결과 통합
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
    }

    // --------------------------------
    // 12. 생성자
    // --------------------------------

    ParallelAllPairsAnalyzer::ParallelAllPairsAnalyzer(
        const ParallelAllPairsConfig& config
    )
        : config_(config)
    {
        // 기존 캐싱 분석 설정 검증 재사용
        const CachedAllPairsAnalyzer validated(
            config_.analysis,
            config_.maxPayloadBytes
        );

        if (config_.workerCount == 0 ||
            config_.workerCount > ThreadPool::MaxWorkers)
        {
            throw std::invalid_argument(
                "Invalid parallel worker count"
            );
        }

        if (config_.concurrency != SGP4Concurrency::Guarded &&
            config_.concurrency != SGP4Concurrency::Isolated)
        {
            throw std::invalid_argument(
                "Invalid SGP4 concurrency policy"
            );
        }
    }

    const ParallelAllPairsConfig&
    ParallelAllPairsAnalyzer::getConfig() const
    {
        return config_;
    }

    // --------------------------------
    // 13. 병렬 전체 위성 쌍 분석
    // --------------------------------

    ParallelAllPairsResult
    ParallelAllPairsAnalyzer::analyze(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        const auto totalStart = Clock::now();

        if (satellites.size() < 2 ||
            satellites.size() >
                config_.analysis.maxSatellites)
        {
            throw std::invalid_argument(
                "Invalid satellite catalog size"
            );
        }

        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid analysis interval"
            );
        }

        // 기존 검색 설정의 유효성 확인
        const ConjunctionDetector detector(
            config_.analysis.search
        );

        const ClosestApproachRefiner refiner(
            config_.analysis.search.timeTolerance
        );

        ParallelAllPairsResult result;

        auto& catalog = result.analysis.catalog;
        auto& stats = catalog.statistics;

        catalog.searchStart = start;
        catalog.searchEnd = end;
        catalog.config = config_.analysis;

        stats.totalSatellites = satellites.size();

        stats.totalPairs =
            AllPairsAnalyzer::calculatePairCount(
                satellites.size()
            );

        catalog.pairs.reserve(stats.totalPairs);

        // --------------------------------
        // 14. 공유 읽기 전용 캐시 구축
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

        const auto cache = callSGP4(
            config_.concurrency,
            [&]
            {
                return SatelliteStateCache(
                    satellites,
                    start,
                    end,
                    cacheConfig
                );
            }
        );

        result.analysis.cacheStatistics =
            cache.getStatistics();

        // --------------------------------
        // 15. 정밀 탐색용 기본 계산기 준비
        // --------------------------------

        const auto initializationStart = Clock::now();

        const auto propagators = callSGP4(
            config_.concurrency,
            [&]
            {
                std::vector<SGP4Propagator> records;

                records.reserve(satellites.size());

                for (const auto& satellite : satellites)
                {
                    records.emplace_back();

                    records.back().initialize(satellite);
                }

                return records;
            }
        );

        stats.initializationTimeMs =
            elapsedMs(initializationStart);

        // --------------------------------
        // 16. ThreadPool 생성
        // --------------------------------

        const auto poolStart = Clock::now();

        // 참조 대상인 cache와 propagators보다
        // 늦게 생성해야 예외 발생 시에도
        // Pool이 먼저 소멸하며 작업을 정리함
        ThreadPool pool(config_.workerCount);

        result.parallel.poolConstructionMs =
            elapsedMs(poolStart);

        const auto pairPhaseStart = Clock::now();

        std::vector<std::future<PairTaskResult>>
            futures;

        futures.reserve(stats.totalPairs);

        // --------------------------------
        // 17. 모든 위성 쌍을 작업으로 등록
        // --------------------------------

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            for (std::size_t j = i + 1;
                 j < satellites.size();
                 ++j)
            {
                futures.push_back(
                    pool.submit(
                        [&, i, j]
                        {
                            return analyzePair(
                                satellites,
                                cache,
                                propagators[i],
                                propagators[j],
                                i,
                                j,
                                config_
                            );
                        }
                    )
                );
            }
        }

        result.parallel.pairTasks =
            futures.size();

        // --------------------------------
        // 18. 등록 순서대로 결과 수집
        // --------------------------------

        for (auto& future : futures)
        {
            auto pair = future.get();

            // Main Thread에서만 최종 결과 수정
            mergePairResult(
                result,
                std::move(pair)
            );
        }

        pool.waitIdle();

        result.parallel.pairPhaseWallMs =
            elapsedMs(pairPhaseStart);

        // --------------------------------
        // 19. Worker 종료 및 통계 수집
        // --------------------------------

        const auto shutdownStart = Clock::now();

        pool.shutdown();

        result.parallel.poolShutdownMs =
            elapsedMs(shutdownStart);

        result.parallel.pool =
            pool.getStatistics();

        // --------------------------------
        // 20. 기존 정렬 규칙 적용
        // --------------------------------

        const auto sortingStart = Clock::now();

        AllPairsAnalyzer::sortEncounters(
            catalog.encounters
        );

        stats.sortingTimeMs =
            elapsedMs(sortingStart);

        if (!validateAccounting(result))
        {
            throw std::logic_error(
                "Parallel analysis accounting mismatch"
            );
        }

        result.parallel.totalWallMs =
            elapsedMs(totalStart);

        stats.totalTimeMs =
            result.parallel.totalWallMs;

        return result;
    }

    // --------------------------------
    // 21. 병렬처리 결과 통계 검증
    // --------------------------------

    bool ParallelAllPairsAnalyzer::validateAccounting(
        const ParallelAllPairsResult& result
    )
    {
        const auto& catalog =
            result.analysis.catalog;

        const auto& stats =
            catalog.statistics;

        const auto& parallel =
            result.parallel;

        const auto& pool =
            parallel.pool;

        return

            CachedAllPairsAnalyzer::validateAccounting(
                result.analysis
            ) &&

            stats.totalPairs ==
                stats.analyzedPairs &&

            stats.analyzedPairs ==
                catalog.pairs.size() &&

            stats.analyzedEncounters ==
                catalog.encounters.size() &&

            stats.unresolvedCandidates ==
                catalog.unresolved.size() &&

            stats.localMinimumCandidates ==
                stats.outsideThreshold +
                stats.unresolvedCandidates +
                stats.analyzedEncounters &&

            parallel.pairTasks ==
                stats.totalPairs &&

            pool.submitted ==
                parallel.pairTasks &&

            pool.completed ==
                pool.submitted &&

            pool.active == 0 &&

            pool.queued == 0 &&

            pool.workerCount > 0 &&

            pool.peakActive > 0 &&

            pool.peakActive <=
                pool.workerCount &&

            !pool.accepting;
    }
}