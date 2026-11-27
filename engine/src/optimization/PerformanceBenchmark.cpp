#include "optimization/PerformanceBenchmark.hpp"

#include "optimization/CachedAllPairsAnalyzer.hpp"
#include "optimization/ParallelAllPairsAnalyzer.hpp"

#include "conjunction/AllPairsAnalyzer.hpp"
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

        constexpr ComparisonTolerance Exact{
            0.0, 0.0, 0.0
        };

        std::size_t indexOf(PerformanceMode mode)
        {
            return static_cast<std::size_t>(mode);
        }

        double elapsedMs(Clock::time_point start)
        {
            return std::chrono::duration<
                double, std::milli
            >(Clock::now() - start).count();
        }

        bool isScreened(PerformanceMode mode)
        {
            return
                mode == PerformanceMode::SpatialTemporalBrute ||
                mode == PerformanceMode::SpatialTemporalHash;
        }

        bool isParallel(PerformanceMode mode)
        {
            return
                mode == PerformanceMode::ParallelGuarded ||
                mode == PerformanceMode::ParallelIsolated;
        }

        double reduction(
            std::uint64_t before,
            std::uint64_t after
        )
        {
            return before == 0
                ? 0.0
                : 100.0 * (
                    1.0 -
                    static_cast<double>(after) /
                    static_cast<double>(before)
                );
        }

        // 실행 결과와 검증용 데이터를 분리.
        struct Execution
        {
            BenchmarkCase item;

            PerformanceRunResult metrics;

            std::optional<
                SpatialTemporalAnalysisResult
            > spatial;
        };

        void captureCache(
            PerformanceRunResult& metrics,
            const CacheStatistics& cache
        )
        {
            metrics.cacheBuildMs =
                cache.buildTimeMs;

            metrics.cachePayloadBytes =
                cache.getPayloadBytes();

            metrics.cacheReservedBytes =
                cache.getReservedPayloadBytes();

            metrics.cacheSGP4Calls =
                cache.sgp4Evaluations;
        }

        void capturePool(
            PerformanceRunResult& metrics,
            const ThreadPoolStatistics& pool
        )
        {
            metrics.submitted = pool.submitted;
            metrics.completed = pool.completed;
            metrics.peakActive = pool.peakActive;
        }

        void captureCatalog(
            PerformanceRunResult& metrics,
            const BenchmarkCase& item
        )
        {
            const auto& s = item.catalog.statistics;
            const auto& r = item.report.statistics;

            metrics.totalPairs = s.totalPairs;
            metrics.analyzedPairs = s.analyzedPairs;

            metrics.prunedPairs =
                s.totalPairs - s.analyzedPairs;

            metrics.coarseEvaluations =
                s.coarseEvaluations;

            metrics.refinementEvaluations =
                s.refinementEvaluations;

            metrics.geometryEvaluations =
                s.geometryEvaluations;

            metrics.boundaryEvaluations =
                s.boundaryEvaluations;

            metrics.raw = r.rawEncounters;
            metrics.merged = r.mergedEncounters;
            metrics.unresolved = r.unresolvedCandidates;
        }

        bool validateCatalog(
            const CatalogConjunctionResult& catalog
        )
        {
            const auto& s = catalog.statistics;

            return
                s.analyzedPairs <= s.totalPairs &&

                s.analyzedPairs == catalog.pairs.size() &&

                s.analyzedEncounters ==
                    catalog.encounters.size() &&

                s.unresolvedCandidates ==
                    catalog.unresolved.size() &&

                s.localMinimumCandidates ==
                    s.outsideThreshold +
                    s.unresolvedCandidates +
                    s.analyzedEncounters;
        }

        // ====================================
        // 1. 개별 엔진 실행
        // ====================================

        Execution execute(
            PerformanceMode mode,
            const PerformanceBenchmarkConfig& config,
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        )
        {
            Execution result;

            auto& m = result.metrics;

            m.mode = mode;

            m.workers =
                isParallel(mode) || isScreened(mode)
                    ? config.workerCount
                    : 1;

            const auto totalStart = Clock::now();
            const auto analysisStart = Clock::now();

            switch (mode)
            {
                // ----------------------------
                // M0. Sequential All-Pairs
                // ----------------------------

                case PerformanceMode::Sequential:
                {
                    const AllPairsAnalyzer analyzer(
                        config.analysis
                    );

                    result.item.catalog =
                        analyzer.analyze(
                            satellites, start, end
                        );

                    m.actualSGP4Calls =
                        result.item.catalog.statistics
                            .getTotalSGP4Evaluations();

                    break;
                }

                // ----------------------------
                // M1. Cached All-Pairs
                // ----------------------------

                case PerformanceMode::Cached:
                {
                    const CachedAllPairsAnalyzer analyzer(
                        config.analysis,
                        config.maxPayloadBytes
                    );

                    auto cached = analyzer.analyze(
                        satellites, start, end
                    );

                    captureCache(
                        m,
                        cached.cacheStatistics
                    );

                    m.actualSGP4Calls =
                        cached.getActualSGP4Calls();

                    // 검증은 측정 구간 외부에서 수행할 수
                    // 있도록 결과 상태를 보존.
                    m.accountingValid =
                        CachedAllPairsAnalyzer
                            ::validateAccounting(cached);

                    result.item.catalog =
                        std::move(cached.catalog);

                    break;
                }

                // ----------------------------
                // M2 / M3. Parallel All-Pairs
                // ----------------------------

                case PerformanceMode::ParallelGuarded:

                case PerformanceMode::ParallelIsolated:
                {
                    ParallelAllPairsConfig parallel;

                    parallel.analysis = config.analysis;

                    parallel.workerCount =
                        config.workerCount;

                    parallel.maxPayloadBytes =
                        config.maxPayloadBytes;

                    parallel.concurrency =
                        mode == PerformanceMode::ParallelGuarded
                            ? SGP4Concurrency::Guarded
                            : SGP4Concurrency::Isolated;

                    const ParallelAllPairsAnalyzer analyzer(
                        parallel
                    );

                    auto run = analyzer.analyze(
                        satellites, start, end
                    );

                    captureCache(
                        m,
                        run.analysis.cacheStatistics
                    );

                    capturePool(
                        m,
                        run.parallel.pool
                    );

                    m.actualSGP4Calls =
                        run.analysis.getActualSGP4Calls();

                    m.accountingValid =
                        ParallelAllPairsAnalyzer
                            ::validateAccounting(run);

                    result.item.catalog =
                        std::move(run.analysis.catalog);

                    break;
                }

                // ----------------------------
                // M4 / M5. Spatial-Temporal
                // ----------------------------

                case PerformanceMode::SpatialTemporalBrute:

                case PerformanceMode::SpatialTemporalHash:
                {
                    SpatialTemporalAnalyzerConfig temporal;

                    temporal.analysis =
                        config.analysis;

                    temporal.workerCount =
                        config.workerCount;

                    temporal.maxPayloadBytes =
                        config.maxPayloadBytes;

                    temporal.isolatedSGP4 = true;

                    temporal.screening.assumedMaxSpeedKmS =
                        config.assumedMaxSpeedKmS;

                    temporal.screening.maxLoadFactor =
                        config.maxLoadFactor;

                    temporal.screening.mode =
                        mode == PerformanceMode::SpatialTemporalBrute
                            ? SpatialScreeningMode::BruteForce
                            : SpatialScreeningMode::SpatialHash;

                    const SpatialTemporalAnalyzer analyzer(
                        temporal
                    );

                    result.spatial.emplace(
                        analyzer.analyze(
                            satellites, start, end
                        )
                    );

                    const auto& run = *result.spatial;

                    captureCache(m, run.cacheStatistics);
                    capturePool(m, run.pool);

                    m.actualSGP4Calls =
                        run.getActualSGP4Calls();

                    const auto& s =
                        run.screening.statistics;

                    m.screeningMs =
                        s.screeningTimeMs;

                    m.screeningDistanceChecks =
                        s.screeningDistanceChecks;

                    m.screeningCellLookups =
                        s.screeningCellLookups;

                    m.fallback =
                        s.fallbackToAllPairs;

                    // 전체 spatial 결과는 Audit에 사용.
                    break;
                }

                default:
                    throw std::invalid_argument(
                        "Unknown performance mode"
                    );
            }

            m.analysisMs = elapsedMs(analysisStart);

            // ====================================
            // 2. 모든 엔진에 동일한 후처리 적용
            // ====================================

            const auto postStart = Clock::now();

            const ConjunctionRiskClassifier classifier;

            const auto& catalog =
                result.spatial
                    ? result.spatial->catalog
                    : result.item.catalog;

            result.item.report =
                classifier.generate(catalog);

            m.postprocessingMs = elapsedMs(postStart);
            m.totalMs = elapsedMs(totalStart);

            // ====================================
            // 3. 비교용 복사 및 추가 검증
            // 측정 시간에 포함하지 않음.
            // ====================================

            if (result.spatial)
            {
                result.item.catalog =
                    result.spatial->catalog;

                m.accountingValid =
                    SpatialTemporalAnalyzer
                        ::validateAccounting(
                            *result.spatial
                        );
            }

            if (mode == PerformanceMode::Sequential)
            {
                m.accountingValid =
                    validateCatalog(result.item.catalog);
            }

            m.accountingValid =
                m.accountingValid &&
                validateCatalog(result.item.catalog);

            captureCatalog(m, result.item);

            return result;
        }

        // ====================================
        // 4. Sequential 기준 결과 비교
        // ====================================

        ComparisonResult auditAgainstBaseline(
            const Execution& baseline,
            Execution& current,
            const std::vector<OMM>& satellites
        )
        {
            auto& m = current.metrics;

            if (current.spatial)
            {
                const auto audit =
                    SpatialTemporalAnalyzer::audit(
                        baseline.item,
                        current.item,
                        *current.spatial,
                        satellites
                    );

                m.matchedRecords =
                    audit.comparison.matched;

                m.expectedMissingSummaries =
                    audit.expectedMissingSummaries;

                m.missingUnresolved =
                    audit.missingPrunedUnresolved;

                m.unexpectedDifferences =
                    audit.unexpectedDifferences;

                m.baselineAgrees =
                    audit.passes() &&
                    baseline.metrics.accountingValid &&
                    m.accountingValid;

                return audit.comparison;
            }

            const auto comparison =
                ConjunctionBenchmark::compare(
                    baseline.item,
                    current.item,
                    Exact
                );

            m.matchedRecords =
                comparison.matched;

            m.unexpectedDifferences =
                comparison.different +
                comparison.leftOnly +
                comparison.rightOnly;

            m.baselineAgrees =
                comparison.agrees() &&

                baseline.metrics.accountingValid &&

                m.accountingValid &&

                CachedAllPairsAnalyzer::sameWorkCounts(
                    baseline.item.catalog.statistics,
                    current.item.catalog.statistics
                ) &&

                CachedAllPairsAnalyzer::sameEncounterDetails(
                    baseline.item.catalog,
                    current.item.catalog
                );

            return comparison;
        }

        // ====================================
        // 5. 반복 실행의 재현성 검증
        // ====================================

        bool sameExecution(
            const Execution& reference,
            const Execution& current
        )
        {
            const auto comparison =
                ConjunctionBenchmark::compare(
                    reference.item,
                    current.item,
                    Exact
                );

            const auto& a = reference.metrics;
            const auto& b = current.metrics;

            if (!comparison.agrees() ||
                !a.accountingValid ||
                !b.accountingValid ||
                a.actualSGP4Calls != b.actualSGP4Calls ||
                a.cacheSGP4Calls != b.cacheSGP4Calls ||
                a.cachePayloadBytes != b.cachePayloadBytes ||
                a.screeningDistanceChecks !=
                    b.screeningDistanceChecks ||
                a.screeningCellLookups !=
                    b.screeningCellLookups ||
                a.fallback != b.fallback)
            {
                return false;
            }

            if (!CachedAllPairsAnalyzer::sameWorkCounts(
                    reference.item.catalog.statistics,
                    current.item.catalog.statistics
                ) ||
                !CachedAllPairsAnalyzer::sameEncounterDetails(
                    reference.item.catalog,
                    current.item.catalog
                ))
            {
                return false;
            }

            if (reference.spatial && current.spatial)
            {
                return
                    reference.spatial->screening.candidates ==
                        current.spatial->screening.candidates &&

                    reference.spatial->screening.pruned ==
                        current.spatial->screening.pruned;
            }

            return
                reference.spatial.has_value() ==
                current.spatial.has_value();
        }

        // ====================================
        // 6. Brute와 Hash 후보 집합 비교
        // ====================================

        bool sameCandidates(
            const Execution& brute,
            const Execution& hash
        )
        {
            if (!brute.spatial || !hash.spatial)
            {
                return false;
            }

            const auto& a = brute.spatial->screening;
            const auto& b = hash.spatial->screening;

            return
                a.candidates == b.candidates &&

                a.pruned == b.pruned &&

                a.statistics.fallbackToAllPairs ==
                    b.statistics.fallbackToAllPairs &&

                brute.metrics.actualSGP4Calls ==
                    hash.metrics.actualSGP4Calls &&

                CachedAllPairsAnalyzer::sameWorkCounts(
                    brute.item.catalog.statistics,
                    hash.item.catalog.statistics
                );
        }
    }

    // ====================================
    // 7. 결과 검증 상태
    // ====================================

    bool PerformanceRunResult::passed() const
    {
        return
            accountingValid &&
            baselineAgrees &&
            repeatAgrees &&
            candidateAgreement;
    }

    // ====================================
    // 8. 생성자
    // ====================================

    PerformanceBenchmark::PerformanceBenchmark(
        const PerformanceBenchmarkConfig& config
    )
        : config_(config)
    {
        if (config_.repetitions < 2 ||
            config_.repetitions > 100 ||
            config_.workerCount == 0 ||
            config_.workerCount >
                ThreadPool::MaxWorkers ||
            config_.maxPayloadBytes == 0)
        {
            throw std::invalid_argument(
                "Invalid benchmark configuration"
            );
        }

        // 기존 엔진의 설정 검증을 재사용.
        SpatialTemporalAnalyzerConfig check;

        check.analysis = config_.analysis;
        check.workerCount = config_.workerCount;
        check.maxPayloadBytes = config_.maxPayloadBytes;

        check.screening.assumedMaxSpeedKmS =
            config_.assumedMaxSpeedKmS;

        check.screening.maxLoadFactor =
            config_.maxLoadFactor;

        const SpatialTemporalAnalyzer validator(check);

        (void)validator;
    }

    const PerformanceBenchmarkConfig&
    PerformanceBenchmark::getConfig() const
    {
        return config_;
    }

    // ====================================
    // 9. 실행 모드 이름
    // ====================================

    const char* PerformanceBenchmark::modeName(
        PerformanceMode mode
    )
    {
        switch (mode)
        {
            case PerformanceMode::Sequential:
                return "sequential";

            case PerformanceMode::Cached:
                return "cached";

            case PerformanceMode::ParallelGuarded:
                return "parallel_guarded";

            case PerformanceMode::ParallelIsolated:
                return "parallel_isolated";

            case PerformanceMode::SpatialTemporalBrute:
                return "spatial_temporal_brute";

            case PerformanceMode::SpatialTemporalHash:
                return "spatial_temporal_hash";

            default:
                throw std::invalid_argument(
                    "Unknown performance mode"
                );
        }
    }

    // ====================================
    // 10. 실행 순서 순환
    // ====================================

    std::array<
        PerformanceMode,
        PerformanceModeCount
    > PerformanceBenchmark::executionOrder(
        std::size_t repetition
    )
    {
        std::array<
            PerformanceMode,
            PerformanceModeCount
        > order{};

        for (std::size_t i = 0;
             i < PerformanceModeCount;
             ++i)
        {
            order[i] = static_cast<PerformanceMode>(
                (i + repetition % PerformanceModeCount) %
                PerformanceModeCount
            );
        }

        // 6회마다 방향을 바꾸어 순서 편향 완화.
        if ((repetition / PerformanceModeCount) % 2 != 0)
        {
            std::reverse(order.begin(), order.end());
        }

        return order;
    }

    // ====================================
    // 11. 통합 성능 실험
    // ====================================

    PerformanceBenchmarkResult PerformanceBenchmark::run(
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
                "Invalid benchmark input"
            );
        }

        PerformanceBenchmarkResult result;

        result.config = config_;
        result.start = start;
        result.end = end;
        result.satelliteCount = satellites.size();

        result.runs.reserve(
            config_.repetitions * PerformanceModeCount
        );

        // ----------------------------
        // Warm-up
        // ----------------------------

        std::array<Execution, PerformanceModeCount>
            references;

        for (std::size_t i = 0;
             i < PerformanceModeCount;
             ++i)
        {
            const auto mode =
                static_cast<PerformanceMode>(i);

            references[i] = execute(
                mode, config_, satellites, start, end
            );
        }

        bool warmupsPassed = true;

        for (std::size_t i = 0;
             i < PerformanceModeCount;
             ++i)
        {
            result.referenceComparisons[i] =
                auditAgainstBaseline(
                    references[0],
                    references[i],
                    satellites
                );

            if (!references[i].metrics.baselineAgrees)
            {
                warmupsPassed = false;
            }
        }

        const auto bruteIndex = indexOf(
            PerformanceMode::SpatialTemporalBrute
        );

        const auto hashIndex = indexOf(
            PerformanceMode::SpatialTemporalHash
        );

        const auto cachedIndex = indexOf(
            PerformanceMode::Cached
        );

        const auto guardedIndex = indexOf(
            PerformanceMode::ParallelGuarded
        );

        const auto isolatedIndex = indexOf(
            PerformanceMode::ParallelIsolated
        );

        const bool candidateMatch =
            sameCandidates(
                references[bruteIndex],
                references[hashIndex]
            );

        const bool parallelCallsMatch =
            references[cachedIndex].metrics.actualSGP4Calls ==
                references[guardedIndex].metrics.actualSGP4Calls &&

            references[cachedIndex].metrics.actualSGP4Calls ==
                references[isolatedIndex].metrics.actualSGP4Calls;

        // ----------------------------
        // 반복 성능 측정
        // ----------------------------

        std::array<
            std::vector<double>,
            PerformanceModeCount
        > times;

        std::size_t globalOrder = 0;

        for (std::size_t r = 0;
             r < config_.repetitions;
             ++r)
        {
            const auto order = executionOrder(r);

            for (const auto mode : order)
            {
                const auto i = indexOf(mode);

                auto current = execute(
                    mode, config_, satellites, start, end
                );

                auto& m = current.metrics;

                m.repetition = r + 1;
                m.executionOrder = ++globalOrder;

                auditAgainstBaseline(
                    references[0],
                    current,
                    satellites
                );

                m.repeatAgrees = sameExecution(
                    references[i],
                    current
                );

                if (isScreened(mode))
                {
                    m.candidateAgreement = candidateMatch;
                }

                if (isParallel(mode))
                {
                    m.accountingValid =
                        m.accountingValid &&
                        parallelCallsMatch &&
                        m.actualSGP4Calls ==
                            references[cachedIndex]
                                .metrics.actualSGP4Calls;
                }

                times[i].push_back(m.totalMs);
                result.runs.push_back(m);
            }
        }

        // ----------------------------
        // 통계 계산
        // ----------------------------

        for (std::size_t i = 0;
             i < PerformanceModeCount;
             ++i)
        {
            auto& s = result.statistics[i];

            s.mode = static_cast<PerformanceMode>(i);

            s.timing =
                ConjunctionBenchmark::summarize(times[i]);

            s.workers =
                references[i].metrics.workers;

            for (const auto& run : result.runs)
            {
                if (indexOf(run.mode) != i)
                {
                    continue;
                }

                if (run.passed())
                {
                    ++s.passedRuns;
                }

                s.meanCacheBuildMs += run.cacheBuildMs;
                s.meanScreeningMs += run.screeningMs;
            }

            const double repetitions =
                static_cast<double>(config_.repetitions);

            s.meanCacheBuildMs /= repetitions;
            s.meanScreeningMs /= repetitions;

            const auto& reference = references[i].metrics;

            s.sgp4ReductionPercent = reduction(
                references[0].metrics.actualSGP4Calls,
                reference.actualSGP4Calls
            );

            s.pairReductionPercent = reduction(
                reference.totalPairs,
                reference.analyzedPairs
            );
        }

        const double sequentialMs =
            result.statistics[0].timing.meanMs;

        const double cachedMs =
            result.statistics[cachedIndex].timing.meanMs;

        result.allPassed =
            warmupsPassed &&
            candidateMatch &&
            parallelCallsMatch;

        for (auto& s : result.statistics)
        {
            const double mean = s.timing.meanMs;

            if (mean > 0.0)
            {
                s.speedupVsSequential =
                    sequentialMs / mean;
            }

            if (sequentialMs > 0.0)
            {
                s.timeReductionPercent =
                    (1.0 - mean / sequentialMs) * 100.0;
            }

            if (isParallel(s.mode) && mean > 0.0)
            {
                s.speedupVsCached = cachedMs / mean;

                s.parallelEfficiencyPercent =
                    *s.speedupVsCached /
                    static_cast<double>(s.workers) *
                    100.0;
            }

            if (s.passedRuns != config_.repetitions)
            {
                result.allPassed = false;
            }
        }

        return result;
    }
}