#include "optimization/SpatialTemporalAnalyzer.hpp"
#include "optimization/ParallelAllPairsAnalyzer.hpp"

#include "conjunction/ConjunctionBenchmark.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

#include "satellite/OMMParser.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace orbit;

namespace
{
    namespace fs = std::filesystem;

    using Clock = std::chrono::steady_clock;

    constexpr std::array<const char*, 2> MODE_NAMES{
        "parallel_all_pairs",
        "spatial_temporal"
    };

    // ====================================
    // 1. 실행 시간 측정
    // ====================================

    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<
            double, std::milli
        >(Clock::now() - start).count();
    }

    // ====================================
    // 2. 명령줄 인자 검증
    // ====================================

    double positive(const std::string& text)
    {
        std::size_t consumed = 0;

        const double value =
            std::stod(text, &consumed);

        if (consumed != text.size() ||
            !std::isfinite(value) ||
            value <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid positive number: " + text
            );
        }

        return value;
    }

    std::size_t integer(
        const std::string& text,
        std::size_t minimum,
        std::size_t maximum
    )
    {
        if (text.empty() ||
            text.find_first_not_of("0123456789") !=
                std::string::npos)
        {
            throw std::invalid_argument(
                "Invalid integer: " + text
            );
        }

        const auto value = std::stoull(text);

        if (value < minimum || value > maximum)
        {
            throw std::invalid_argument(
                "Integer outside supported range"
            );
        }

        return static_cast<std::size_t>(value);
    }

    const char* boolean(bool value)
    {
        return value ? "true" : "false";
    }

    const char* screeningModeName(
        SpatialScreeningMode mode
    )
    {
        switch (mode)
        {
            case SpatialScreeningMode::Auto:
                return "auto";

            case SpatialScreeningMode::BruteForce:
                return "brute";

            case SpatialScreeningMode::SpatialHash:
                return "hash";

            default:
                throw std::invalid_argument(
                    "Unknown screening mode"
                );
        }
    }

    SpatialScreeningMode parseScreeningMode(
        const std::string& text
    )
    {
        if (text == "auto")
        {
            return SpatialScreeningMode::Auto;
        }

        if (text == "brute")
        {
            return SpatialScreeningMode::BruteForce;
        }

        if (text == "hash")
        {
            return SpatialScreeningMode::SpatialHash;
        }

        throw std::invalid_argument(
            "Invalid screening mode"
        );
    }

    // ====================================
    // 3. 파일 출력 함수
    // ====================================

    std::ofstream openFile(const fs::path& path)
    {
        std::ofstream out(
            path,
            std::ios::binary | std::ios::trunc
        );

        out.imbue(std::locale::classic());

        out << std::setprecision(
            std::numeric_limits<double>::max_digits10
        );

        if (!out)
        {
            throw std::runtime_error(
                "Cannot open file: " + path.string()
            );
        }

        return out;
    }

    void closeFile(std::ofstream& out)
    {
        out.close();

        if (!out)
        {
            throw std::runtime_error(
                "Output file write failed"
            );
        }
    }

    // CSV 문자열의 쉼표, 따옴표 등을 안전하게 처리
    std::string csvText(const std::string& value)
    {
        std::string result = "\"";

        for (char c : value)
        {
            if (c == '"')
            {
                result += "\"\"";
            }
            else
            {
                result += c;
            }
        }

        result += '"';

        return result;
    }

    // ====================================
    // 4. 실행 결과 구조체
    // ====================================

    struct BaselineRun
    {
        BenchmarkCase item;

        CacheStatistics cache;

        ThreadPoolStatistics pool;

        std::uint64_t sgp4Calls{0};

        double totalMs{0.0};

        bool accountingValid{false};
    };

    struct ScreenedRun
    {
        SpatialTemporalAnalysisResult analysis;

        ConjunctionRiskReport report;

        double totalMs{0.0};
    };

    // ====================================
    // 5. 기존 Parallel All-Pairs 실행
    // ====================================

    BaselineRun executeBaseline(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const SpatialTemporalAnalyzerConfig& config
    )
    {
        BaselineRun run;

        const auto begin = Clock::now();

        ParallelAllPairsConfig parallelConfig;

        parallelConfig.analysis =
            config.analysis;

        parallelConfig.workerCount =
            config.workerCount;

        parallelConfig.maxPayloadBytes =
            config.maxPayloadBytes;

        parallelConfig.concurrency =
            config.isolatedSGP4
                ? SGP4Concurrency::Isolated
                : SGP4Concurrency::Guarded;

        const ParallelAllPairsAnalyzer analyzer(
            parallelConfig
        );

        auto result = analyzer.analyze(
            satellites,
            start,
            end
        );

        run.accountingValid =
            ParallelAllPairsAnalyzer::validateAccounting(
                result
            );

        run.cache =
            result.analysis.cacheStatistics;

        run.pool =
            result.parallel.pool;

        run.sgp4Calls =
            result.analysis.getActualSGP4Calls();

        run.item.catalog =
            std::move(result.analysis.catalog);

        const ConjunctionRiskClassifier classifier;

        run.item.report =
            classifier.generate(run.item.catalog);

        run.totalMs =
            elapsedMs(begin);

        return run;
    }

    // ====================================
    // 6. Spatial-Temporal 실행
    // ====================================

    ScreenedRun executeScreened(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const SpatialTemporalAnalyzerConfig& config
    )
    {
        ScreenedRun run;

        const auto begin = Clock::now();

        const SpatialTemporalAnalyzer analyzer(
            config
        );

        run.analysis = analyzer.analyze(
            satellites,
            start,
            end
        );

        const ConjunctionRiskClassifier classifier;

        run.report =
            classifier.generate(run.analysis.catalog);

        run.totalMs =
            elapsedMs(begin);

        return run;
    }

    BenchmarkCase makeCase(
        const ScreenedRun& run
    )
    {
        // 검증용 복사는 벤치마크 시간 외부에서 수행
        return {
            run.analysis.catalog,
            run.report
        };
    }

    // ====================================
    // 7. Baseline 반복 실행 검증
    // ====================================

    bool baselineAgrees(
        const BaselineRun& reference,
        const BaselineRun& candidate
    )
    {
        const auto comparison =
            ConjunctionBenchmark::compare(
                reference.item,
                candidate.item,
                {0.0, 0.0, 0.0}
            );

        return

            comparison.agrees() &&

            reference.accountingValid &&

            candidate.accountingValid &&

            reference.sgp4Calls ==
                candidate.sgp4Calls &&

            CachedAllPairsAnalyzer::sameWorkCounts(
                reference.item.catalog.statistics,
                candidate.item.catalog.statistics
            ) &&

            CachedAllPairsAnalyzer::sameEncounterDetails(
                reference.item.catalog,
                candidate.item.catalog
            );
    }

    // ====================================
    // 8. Screened 반복 실행 검증
    // ====================================

    bool screenedAgrees(
        const ScreenedRun& reference,
        const ScreenedRun& candidate
    )
    {
        const auto left = makeCase(reference);
        const auto right = makeCase(candidate);

        const auto comparison =
            ConjunctionBenchmark::compare(
                left,
                right,
                {0.0, 0.0, 0.0}
            );

        const auto& a = reference.analysis;
        const auto& b = candidate.analysis;

        const auto& sa = a.screening.statistics;
        const auto& sb = b.screening.statistics;

        return

            comparison.agrees() &&

            CachedAllPairsAnalyzer::sameWorkCounts(
                left.catalog.statistics,
                right.catalog.statistics
            ) &&

            CachedAllPairsAnalyzer::sameEncounterDetails(
                left.catalog,
                right.catalog
            ) &&

            a.screening.candidates ==
                b.screening.candidates &&

            a.screening.pruned ==
                b.screening.pruned &&

            sa.screeningDistanceChecks ==
                sb.screeningDistanceChecks &&

            sa.screeningCellLookups ==
                sb.screeningCellLookups &&

            sa.searchedSnapshots ==
                sb.searchedSnapshots &&

            sa.fallbackToAllPairs ==
                sb.fallbackToAllPairs &&

            sa.usedHash == sb.usedHash &&

            sa.expandedRadiusKm ==
                sb.expandedRadiusKm &&

            a.getActualSGP4Calls() ==
                b.getActualSGP4Calls() &&

            SpatialTemporalAnalyzer::validateAccounting(a) &&

            SpatialTemporalAnalyzer::validateAccounting(b);
    }

    // ====================================
    // 9. 벤치마크 CSV 헤더
    // ====================================

    void writeHeader(std::ostream& out)
    {
        out
            << "mode,repetition,execution_order,"
            << "total_ms,analysis_ms,postprocessing_ms,"
            << "cache_build_ms,screening_ms,"
            << "total_pairs,analyzed_pairs,pruned_pairs,"
            << "screening_distance_checks,"
            << "screening_cell_lookups,"
            << "coarse_pair_evaluations,"
            << "refinement_pair_evaluations,"
            << "geometry_pair_evaluations,"
            << "boundary_pair_evaluations,"
            << "actual_sgp4_calls,cache_sgp4_calls,"
            << "submitted,completed,peak_active,"
            << "raw,merged,unresolved,"
            << "fallback,repeat_agrees,"
            << "accounting_valid,baseline_audit_pass"
            << "\r\n";
    }

    // ====================================
    // 10. 개별 실행 결과 저장
    // ====================================

    void writeRun(
        std::ostream& out,
        const char* mode,
        std::size_t repetition,
        std::size_t order,
        double totalMs,
        const CatalogConjunctionResult& catalog,
        const ConjunctionRiskReport& report,
        const CacheStatistics& cache,
        const ThreadPoolStatistics& pool,
        std::uint64_t sgp4Calls,
        const SpatialTemporalStatistics* screen,
        bool repeatAgrees,
        bool accountingValid,
        bool auditPassed
    )
    {
        const auto& s = catalog.statistics;
        const auto& r = report.statistics;

        out
            << mode << ','
            << repetition << ','
            << order << ','

            << totalMs << ','
            << s.totalTimeMs << ','
            << r.totalTimeMs << ','

            << cache.buildTimeMs << ','

            << (
                screen
                    ? screen->screeningTimeMs
                    : 0.0
            ) << ','

            << s.totalPairs << ','
            << s.analyzedPairs << ','

            << (
                screen
                    ? screen->prunedPairs
                    : 0
            ) << ','

            << (
                screen
                    ? screen->screeningDistanceChecks
                    : 0
            ) << ','

            << (
                screen
                    ? screen->screeningCellLookups
                    : 0
            ) << ','

            << s.coarseEvaluations << ','
            << s.refinementEvaluations << ','
            << s.geometryEvaluations << ','
            << s.boundaryEvaluations << ','

            << sgp4Calls << ','
            << cache.sgp4Evaluations << ','

            << pool.submitted << ','
            << pool.completed << ','
            << pool.peakActive << ','

            << r.rawEncounters << ','
            << r.mergedEncounters << ','
            << r.unresolvedCandidates << ','

            << boolean(
                screen &&
                screen->fallbackToAllPairs
            ) << ','

            << boolean(repeatAgrees) << ','
            << boolean(accountingValid) << ','
            << boolean(auditPassed)

            << "\r\n";
    }

    // ====================================
    // 11. 후보 및 제외된 위성 쌍 저장
    // ====================================

    void writePairs(
        const fs::path& path,
        const SpatialTemporalAnalysisResult& result,
        const std::vector<OMM>& satellites
    )
    {
        auto out = openFile(path);

        out
            << "primary_id,secondary_id,"
            << "primary_name,secondary_name,status"
            << "\r\n";

        const auto write =
            [&](const CandidatePair& pair,
                const char* status)
            {
                const auto& a =
                    satellites.at(pair.primaryIndex);

                const auto& b =
                    satellites.at(pair.secondaryIndex);

                out
                    << a.noradId << ','
                    << b.noradId << ','

                    << csvText(a.name) << ','
                    << csvText(b.name) << ','

                    << status << "\r\n";
            };

        for (const auto& pair :
             result.screening.candidates)
        {
            write(pair, "ANALYZED");
        }

        for (const auto& pair :
             result.screening.pruned)
        {
            write(pair, "SCREENED_OUT_CONDITIONAL");
        }

        closeFile(out);
    }

    // ====================================
    // 12. Baseline 비교 레코드 저장
    // ====================================

    void writeComparison(
        const fs::path& path,
        const ComparisonResult& comparison
    )
    {
        auto out = openFile(path);

        out
            << "kind,primary_id,secondary_id,status,"
            << "baseline_time_utc,screened_time_utc,"
            << "baseline_distance_km,"
            << "screened_distance_km,"
            << "baseline_attributes,"
            << "screened_attributes"
            << "\r\n";

        for (const auto& row : comparison.rows)
        {
            const auto& record =
                row.left
                    ? *row.left
                    : row.right.value();

            out
                << record.kind << ','
                << record.primaryId << ','
                << record.secondaryId << ','
                << row.status << ',';

            if (row.left && row.left->time)
            {
                out << TimeUtils::toISO8601(
                    *row.left->time
                );
            }

            out << ',';

            if (row.right && row.right->time)
            {
                out << TimeUtils::toISO8601(
                    *row.right->time
                );
            }

            out << ',';

            if (row.left)
            {
                out << row.left->distanceKm;
            }

            out << ',';

            if (row.right)
            {
                out << row.right->distanceKm;
            }

            out << ',';

            if (row.left)
            {
                out << csvText(
                    row.left->attributes
                );
            }

            out << ',';

            if (row.right)
            {
                out << csvText(
                    row.right->attributes
                );
            }

            out << "\r\n";
        }

        closeFile(out);
    }

    // ====================================
    // 13. 실행 시간 통계 출력
    // ====================================

    void printTiming(
        const char* name,
        const TimingStatistics& timing
    )
    {
        std::cout
            << "\n[" << name << "]\n"

            << "Mean: "
            << timing.meanMs << " ms\n"

            << "Median: "
            << timing.medianMs << " ms\n"

            << "Sample StdDev: "
            << timing.sampleStdDevMs << " ms\n"

            << "Min: "
            << timing.minMs << " ms\n"

            << "Max: "
            << timing.maxMs << " ms\n";
    }

    void printReduction(
        const char* name,
        std::uint64_t before,
        std::uint64_t after
    )
    {
        std::cout
            << name << ": ";

        if (before == 0)
        {
            std::cout << "n/a\n";
            return;
        }

        const double reduction =
            (
                1.0 -
                static_cast<double>(after) /
                static_cast<double>(before)
            ) * 100.0;

        std::cout
            << reduction << " %\n";
    }
}

// ====================================
// 14. Main
// ====================================

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        // --------------------------------
        // 15. 명령줄 인자
        // --------------------------------

        if (argc < 4 || argc > 12)
        {
            throw std::invalid_argument(
                "Usage: spatial_temporal_engine "
                "<omm_csv> <start_utc> <new_output_dir> "
                "[workers] [duration_hours] "
                "[step_seconds] [threshold_km] "
                "[repetitions] [speed_bound_km_s|none] "
                "[auto|brute|hash] [guarded|isolated]"
            );
        }

        const fs::path input = argv[1];

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const fs::path outputDir = argv[3];

        SpatialTemporalAnalyzerConfig config;

        config.workerCount =
            argc >= 5
                ? integer(
                    argv[4],
                    1,
                    ThreadPool::MaxWorkers
                )
                : 4;

        const double hours =
            argc >= 6
                ? positive(argv[5])
                : 24.0;

        if (hours > 168.0)
        {
            throw std::invalid_argument(
                "Duration exceeds 168 hours"
            );
        }

        const auto end =
            TimeUtils::addMinutes(
                start,
                hours * 60.0
            );

        config.analysis.search.stepSeconds =
            argc >= 7
                ? positive(argv[6])
                : 30.0;

        config.analysis.search.screeningThresholdKm =
            argc >= 8
                ? positive(argv[7])
                : 100.0;

        config.analysis.search.timeTolerance =
            0.1;

        config.analysis.method =
            RefinementMethod::Bisection;

        config.analysis.maxSatellites =
            100;

        const auto repetitions =
            argc >= 9
                ? integer(argv[8], 2, 100)
                : 30;

        const std::string speedBound =
            argc >= 10
                ? argv[9]
                : "none";

        if (speedBound != "none")
        {
            config.screening.assumedMaxSpeedKmS =
                positive(speedBound);
        }

        config.screening.mode =
            argc >= 11
                ? parseScreeningMode(argv[10])
                : SpatialScreeningMode::Auto;

        config.screening.hashMinSatellites =
            64;

        config.screening.maxLoadFactor =
            0.5f;

        const std::string policy =
            argc >= 12
                ? argv[11]
                : "guarded";

        if (policy == "guarded")
        {
            config.isolatedSGP4 = false;
        }
        else if (policy == "isolated")
        {
            config.isolatedSGP4 = true;
        }
        else
        {
            throw std::invalid_argument(
                "Invalid SGP4 policy"
            );
        }

        const SpatialTemporalAnalyzer configCheck(
            config
        );

        (void)configCheck;

        // --------------------------------
        // 16. 입력 스냅샷 보존
        // --------------------------------

        if (fs::exists(outputDir))
        {
            throw std::runtime_error(
                "Output directory already exists"
            );
        }

        if (!fs::create_directories(outputDir))
        {
            throw std::runtime_error(
                "Cannot create output directory"
            );
        }

        const auto snapshot =
            outputDir / "input_omm.csv";

        fs::copy_file(input, snapshot);

        const auto satellites =
            OMMParser::loadFromFile(
                snapshot.string()
            );

        if (satellites.size() < 2 ||
            satellites.size() >
                config.analysis.maxSatellites)
        {
            throw std::invalid_argument(
                "Invalid satellite catalog size"
            );
        }

        // --------------------------------
        // 17. 실험 설정 저장
        // --------------------------------

        auto settings = openFile(
            outputDir / "settings.txt"
        );

        settings
            << "start_utc="
            << TimeUtils::toISO8601(start) << "\n"

            << "end_utc="
            << TimeUtils::toISO8601(end) << "\n"

            << "workers="
            << config.workerCount << "\n"

            << "step_seconds="
            << config.analysis.search.stepSeconds << "\n"

            << "threshold_km="
            << config.analysis.search
                   .screeningThresholdKm << "\n"

            << "assumed_speed_bound_km_s="
            << speedBound << "\n"

            << "numerical_margin_km="
            << config.screening.numericalMarginKm
            << "\n"

            << "screening_mode="
            << screeningModeName(
                config.screening.mode
            ) << "\n"

            << "hash_min_satellites="
            << config.screening.hashMinSatellites
            << "\n"

            << "max_load_factor="
            << config.screening.maxLoadFactor
            << "\n"

            << "sgp4_policy="
            << policy << "\n"

            << "max_payload_bytes="
            << config.maxPayloadBytes << "\n"

            << "time_tolerance_seconds="
            << config.analysis.search.timeTolerance
            << "\n"

            << "repetitions="
            << repetitions << "\n"

            << "method=bisection\n"
            << "warmups_per_mode=1\n"
            << "comparison_tolerance=0\n"
            << "continuous_bound_certified=false\n";

        closeFile(settings);

        std::cout
            << "====================================\n"
            << "      ORBIT Lab - Phase 4\n"
            << "      Spatial-Temporal Benchmark\n"
            << "====================================\n\n"

            << "Satellites: "
            << satellites.size() << "\n"

            << "Total Pairs: "
            << AllPairsAnalyzer::calculatePairCount(
                satellites.size()
            ) << "\n"

            << "Workers: "
            << config.workerCount << "\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"

            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"

            << "Assumed Speed Bound: "
            << speedBound << "\n"

            << "Screening Mode: "
            << screeningModeName(
                config.screening.mode
            ) << "\n"

            << "SGP4 Policy: "
            << policy << "\n"

            << "Repetitions Per Mode: "
            << repetitions << "\n"

            << "Warmups Per Mode: 1\n";

        // --------------------------------
        // 18. Warm-up 및 비교 기준 확보
        // --------------------------------

        const auto reference =
            executeBaseline(
                satellites,
                start,
                end,
                config
            );

        const auto screenedReference =
            executeScreened(
                satellites,
                start,
                end,
                config
            );

        const auto referenceCase =
            makeCase(screenedReference);

        const auto referenceAudit =
            SpatialTemporalAnalyzer::audit(
                reference.item,
                referenceCase,
                screenedReference.analysis,
                satellites
            );

        // 실패한 실험도 원인을 확인할 수 있도록
        // 후보 목록 및 비교 레코드를 먼저 저장.
        writePairs(
            outputDir / "candidate_pairs.csv",
            screenedReference.analysis,
            satellites
        );

        writeComparison(
            outputDir / "comparison_records.csv",
            referenceAudit.comparison
        );

        if (!reference.accountingValid ||
            !referenceAudit.passes())
        {
            std::cerr
                << "\n[WARM-UP VALIDATION FAILED]\n"

                << "Unexpected Differences: "
                << referenceAudit
                       .unexpectedDifferences
                << "\n"

                << "Missing Pruned Unresolved: "
                << referenceAudit
                       .missingPrunedUnresolved
                << "\n"

                << "Encounter Details: "
                << (
                    referenceAudit
                        .encounterDetailsMatch
                        ? "PASS"
                        : "FAIL"
                ) << "\n"

                << "Accounting: "
                << (
                    referenceAudit.accountingValid
                        ? "PASS"
                        : "FAIL"
                ) << "\n"

                << "Overall Validation: FAIL\n"

                << "Diagnostic Output: "
                << outputDir.string() << "\n";

            return 1;
        }

        // --------------------------------
        // 19. 반복 측정 준비
        // --------------------------------

        auto csv = openFile(
            outputDir / "benchmark_results.csv"
        );

        writeHeader(csv);

        std::array<std::vector<double>, 2>
            timings;

        std::array<std::size_t, 2>
            passed{0, 0};

        std::size_t executionOrder = 0;

        std::size_t auditPassedRuns = 0;

        double screeningTimeSum = 0.0;

        double baselineCacheTimeSum = 0.0;

        double screenedCacheTimeSum = 0.0;

        // --------------------------------
        // 20. 반복 벤치마크
        // --------------------------------

        for (std::size_t r = 0;
             r < repetitions;
             ++r)
        {
            for (std::size_t position = 0;
                 position < 2;
                 ++position)
            {
                const auto mode =
                    (r + position) % 2;

                ++executionOrder;

                if (mode == 0)
                {
                    const auto run =
                        executeBaseline(
                            satellites,
                            start,
                            end,
                            config
                        );

                    timings[0].push_back(
                        run.totalMs
                    );

                    baselineCacheTimeSum +=
                        run.cache.buildTimeMs;

                    const bool repeat =
                        baselineAgrees(
                            reference,
                            run
                        );

                    if (repeat)
                    {
                        ++passed[0];
                    }

                    writeRun(
                        csv,
                        MODE_NAMES[0],
                        r + 1,
                        executionOrder,
                        run.totalMs,
                        run.item.catalog,
                        run.item.report,
                        run.cache,
                        run.pool,
                        run.sgp4Calls,
                        nullptr,
                        repeat,
                        run.accountingValid,
                        repeat
                    );
                }
                else
                {
                    const auto run =
                        executeScreened(
                            satellites,
                            start,
                            end,
                            config
                        );

                    timings[1].push_back(
                        run.totalMs
                    );

                    screeningTimeSum +=
                        run.analysis.screening
                            .statistics.screeningTimeMs;

                    screenedCacheTimeSum +=
                        run.analysis
                            .cacheStatistics.buildTimeMs;

                    const bool repeat =
                        screenedAgrees(
                            screenedReference,
                            run
                        );

                    const auto item =
                        makeCase(run);

                    const auto audit =
                        SpatialTemporalAnalyzer::audit(
                            reference.item,
                            item,
                            run.analysis,
                            satellites
                        );

                    if (audit.passes())
                    {
                        ++auditPassedRuns;
                    }

                    if (repeat && audit.passes())
                    {
                        ++passed[1];
                    }
                    else
                    {
                        std::cerr
                            << "[VALIDATION FAILED] "
                            << "Screened repetition "
                            << r + 1 << "\n";

                        writeComparison(
                            outputDir /
                            (
                                "failed_comparison_" +
                                std::to_string(r + 1) +
                                ".csv"
                            ),
                            audit.comparison
                        );
                    }

                    writeRun(
                        csv,
                        MODE_NAMES[1],
                        r + 1,
                        executionOrder,
                        run.totalMs,
                        run.analysis.catalog,
                        run.report,
                        run.analysis.cacheStatistics,
                        run.analysis.pool,
                        run.analysis.getActualSGP4Calls(),
                        &run.analysis.screening.statistics,
                        repeat,
                        audit.accountingValid,
                        audit.passes()
                    );
                }
            }
        }

        closeFile(csv);

        // --------------------------------
        // 21. 성능 통계 계산
        // --------------------------------

        const std::array<TimingStatistics, 2>
            statistics{
                ConjunctionBenchmark::summarize(
                    timings[0]
                ),
                ConjunctionBenchmark::summarize(
                    timings[1]
                )
            };

        auto summary = openFile(
            outputDir / "benchmark_statistics.csv"
        );

        summary
            << "mode,repetitions,mean_ms,median_ms,"
            << "sample_stddev_ms,min_ms,max_ms,"
            << "passed_runs\r\n";

        for (std::size_t mode = 0;
             mode < 2;
             ++mode)
        {
            const auto& t =
                statistics[mode];

            summary
                << MODE_NAMES[mode] << ','
                << repetitions << ','
                << t.meanMs << ','
                << t.medianMs << ','
                << t.sampleStdDevMs << ','
                << t.minMs << ','
                << t.maxMs << ','
                << passed[mode] << "\r\n";
        }

        closeFile(summary);

        printTiming(
            "PARALLEL ALL-PAIRS",
            statistics[0]
        );

        printTiming(
            "SPATIAL-TEMPORAL",
            statistics[1]
        );

        // --------------------------------
        // 22. 전체 성능 비교
        // --------------------------------

        std::cout << "\n[PERFORMANCE]\n";

        if (statistics[1].meanMs > 0.0)
        {
            std::cout
                << "End-to-End Speedup: "
                << statistics[0].meanMs /
                   statistics[1].meanMs
                << " x\n";
        }

        if (statistics[0].meanMs > 0.0)
        {
            std::cout
                << "Mean Time Reduction: "
                << (
                    1.0 -
                    statistics[1].meanMs /
                    statistics[0].meanMs
                ) * 100.0
                << " %\n";
        }

        std::cout
            << "Mean Baseline Cache Build: "
            << baselineCacheTimeSum /
               static_cast<double>(repetitions)
            << " ms\n"

            << "Mean Screened Cache Build: "
            << screenedCacheTimeSum /
               static_cast<double>(repetitions)
            << " ms\n"

            << "Mean Screening Time: "
            << screeningTimeSum /
               static_cast<double>(repetitions)
            << " ms\n";

        // --------------------------------
        // 23. 후보 선별 통계
        // --------------------------------

        const auto& result =
            screenedReference.analysis;

        const auto& screen =
            result.screening.statistics;

        std::cout
            << "\n[SPATIAL-TEMPORAL SCREENING]\n"

            << "Observed Max Sampled Speed: "
            << screen.observedMaxSpeedKmS
            << " km/s\n"

            << "Max Sample Step: "
            << screen.maxStepSeconds
            << " sec\n"

            << "Expanded Radius: "
            << screen.expandedRadiusKm
            << " km\n"

            << "Total Pairs: "
            << screen.totalPairs << "\n"

            << "Candidate Pairs: "
            << screen.candidatePairs << "\n"

            << "Pruned Pairs: "
            << screen.prunedPairs << "\n"

            << "Pair Reduction: "
            << screen.getPairReductionPercent()
            << " %\n"

            << "Searched Snapshots: "
            << screen.searchedSnapshots
            << " / "
            << screen.totalSnapshots << "\n"

            << "Screening Distance Checks: "
            << screen.screeningDistanceChecks
            << "\n"

            << "Screening Cell Lookups: "
            << screen.screeningCellLookups
            << "\n"

            << "Hash Selected: "
            << boolean(screen.usedHash)
            << "\n"

            << "Fallback To All-Pairs: "
            << boolean(screen.fallbackToAllPairs)
            << "\n"

            << "Fallback Reason: "
            << screen.fallbackReason << "\n"

            << "Full Pair Coverage: "
            << boolean(result.isFullCoverage())
            << "\n";

        // --------------------------------
        // 24. 작업량 및 SGP4 호출량
        // --------------------------------

        const auto& before =
            reference.item.catalog.statistics;

        const auto& after =
            result.catalog.statistics;

        std::cout
            << "\n[WORK STATISTICS]\n"

            << "Baseline Coarse Evaluations: "
            << before.coarseEvaluations << "\n"

            << "Screened Coarse Evaluations: "
            << after.coarseEvaluations << "\n";

        printReduction(
            "Coarse Evaluation Reduction",
            before.coarseEvaluations,
            after.coarseEvaluations
        );

        std::cout
            << "Baseline Refinement Evaluations: "
            << before.refinementEvaluations << "\n"

            << "Screened Refinement Evaluations: "
            << after.refinementEvaluations << "\n";

        printReduction(
            "Refinement Evaluation Reduction",
            before.refinementEvaluations,
            after.refinementEvaluations
        );

        std::cout
            << "Baseline Actual SGP4 Calls: "
            << reference.sgp4Calls << "\n"

            << "Screened Actual SGP4 Calls: "
            << result.getActualSGP4Calls()
            << "\n"

            << "Cache SGP4 Calls: "
            << result.cacheStatistics.sgp4Evaluations
            << "\n";

        printReduction(
            "Actual SGP4 Call Reduction",
            reference.sgp4Calls,
            result.getActualSGP4Calls()
        );

        std::cout
            << "Baseline Tasks: "
            << reference.pool.submitted << "\n"

            << "Screened Tasks: "
            << result.pool.submitted << "\n"

            << "Screened Completed: "
            << result.pool.completed << "\n"

            << "Screened Peak Active: "
            << result.pool.peakActive << "\n";

        // --------------------------------
        // 25. 이벤트 통계
        // --------------------------------

        const auto& baselineReport =
            reference.item.report.statistics;

        const auto& screenedReport =
            screenedReference.report.statistics;

        std::cout
            << "\n[ENCOUNTER STATISTICS]\n"

            << "Baseline Raw: "
            << baselineReport.rawEncounters << "\n"

            << "Screened Raw: "
            << screenedReport.rawEncounters << "\n"

            << "Baseline Merged: "
            << baselineReport.mergedEncounters << "\n"

            << "Screened Merged: "
            << screenedReport.mergedEncounters << "\n"

            << "Baseline Unresolved: "
            << baselineReport.unresolvedCandidates
            << "\n"

            << "Screened Unresolved: "
            << screenedReport.unresolvedCandidates
            << "\n";

        // --------------------------------
        // 26. Baseline Audit
        // --------------------------------

        const auto& comparison =
            referenceAudit.comparison;

        std::cout
            << "\n[BASELINE AUDIT]\n"

            << "Matched Records: "
            << comparison.matched << "\n"

            << "Different Records: "
            << comparison.different << "\n"

            << "Baseline Only: "
            << comparison.leftOnly << "\n"

            << "Screened Only: "
            << comparison.rightOnly << "\n"

            << "Expected Missing Summaries: "
            << referenceAudit.expectedMissingSummaries
            << "\n"

            << "Missing Pruned Summaries: "
            << referenceAudit.missingPrunedSummaries
            << "\n"

            << "Missing Pruned Unresolved: "
            << referenceAudit.missingPrunedUnresolved
            << "\n"

            << "Unexpected Differences: "
            << referenceAudit.unexpectedDifferences
            << "\n"

            << "Encounter Detail Agreement: "
            << (
                referenceAudit.encounterDetailsMatch
                    ? "PASS"
                    : "FAIL"
            ) << "\n"

            << "Accounting: "
            << (
                referenceAudit.accountingValid
                    ? "PASS"
                    : "FAIL"
            ) << "\n";

        // --------------------------------
        // 27. 최종 반복 검증
        // --------------------------------

        const bool allPassed =
            passed[0] == repetitions &&
            passed[1] == repetitions &&
            auditPassedRuns == repetitions;

        std::cout
            << "\n[REPEAT VALIDATION]\n"

            << "Baseline: "
            << passed[0] << " / "
            << repetitions << "\n"

            << "Screened: "
            << passed[1] << " / "
            << repetitions << "\n"

            << "Baseline Audit: "
            << auditPassedRuns << " / "
            << repetitions << "\n"

            << "Overall Validation: "
            << (allPassed ? "PASS" : "FAIL")
            << "\n"

            << "Output Directory: "
            << outputDir.string() << "\n"

            << "\nNOTE: Both modes include cache "
            << "construction, analysis and classification.\n"

            << "Speed bounds are assumed, not certified.\n"

            << "Pruned pairs have no computed TCA "
            << "or minimum-distance summary.\n"

            << "Screening correctness is conditional "
            << "on the motion bound.\n"

            << "This is not collision probability "
            << "analysis or continuous-time certification.\n";

        return allPassed ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << "\n";

        return 1;
    }
}