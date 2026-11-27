#include <iostream>
#include <iomanip>
#include <fstream>
#include <filesystem>
#include <array>
#include <vector>
#include <string>
#include <chrono>
#include <cmath>
#include <limits>
#include <locale>
#include <stdexcept>
#include <utility>

#include "satellite/OMMParser.hpp"

#include "conjunction/ConjunctionBenchmark.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

#include "optimization/ParallelAllPairsAnalyzer.hpp"

using namespace orbit;

namespace
{
    namespace fs = std::filesystem;

    using Clock = std::chrono::steady_clock;

    constexpr std::array<const char*, 2> modeNames{
        "cached_sequential",
        "cached_parallel"
    };

    struct Run
    {
        BenchmarkCase item;

        CacheStatistics cache;

        ParallelAllPairsStatistics parallel;

        std::uint64_t sgp4Calls{0};

        double totalMs{0.0};

        bool accountingValid{false};
    };

    struct Verification
    {
        ComparisonResult core;

        bool workMatch{false};
        bool detailMatch{false};
        bool accountingMatch{false};

        bool agrees() const
        {
            return
                core.agrees() &&
                workMatch &&
                detailMatch &&
                accountingMatch;
        }
    };

    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<double, std::milli>(
            Clock::now() - start
        ).count();
    }

    // --------------------------------
    // 1. 명령줄 인자 검증
    // --------------------------------

    std::size_t integer(
        const std::string& text,
        std::size_t low,
        std::size_t high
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

        if (value < low || value > high)
        {
            throw std::invalid_argument(
                "Integer outside permitted range: " + text
            );
        }

        return static_cast<std::size_t>(value);
    }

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

    const char* boolean(bool value)
    {
        return value ? "true" : "false";
    }

    // --------------------------------
    // 2. 파일 출력 함수
    // --------------------------------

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
                "Cannot open: " + path.string()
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

    // --------------------------------
    // 3. 전체 분석 실행
    // --------------------------------

    Run execute(
        std::size_t mode,
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const ParallelAllPairsConfig& config
    )
    {
        Run run;

        const auto begin = Clock::now();

        if (mode == 0)
        {
            const CachedAllPairsAnalyzer analyzer(
                config.analysis,
                config.maxPayloadBytes
            );

            auto result = analyzer.analyze(
                satellites,
                start,
                end
            );

            run.cache = result.cacheStatistics;

            run.sgp4Calls =
                result.getActualSGP4Calls();

            run.accountingValid =
                CachedAllPairsAnalyzer::validateAccounting(
                    result
                );

            run.item.catalog =
                std::move(result.catalog);
        }
        else
        {
            const ParallelAllPairsAnalyzer analyzer(
                config
            );

            auto result = analyzer.analyze(
                satellites,
                start,
                end
            );

            run.cache =
                result.analysis.cacheStatistics;

            run.sgp4Calls =
                result.analysis.getActualSGP4Calls();

            run.parallel =
                result.parallel;

            run.accountingValid =
                ParallelAllPairsAnalyzer::validateAccounting(
                    result
                );

            run.item.catalog =
                std::move(result.analysis.catalog);
        }

        // 두 방식 모두 동일한 후처리 적용
        const ConjunctionRiskClassifier classifier;

        run.item.report =
            classifier.generate(run.item.catalog);

        run.totalMs = elapsedMs(begin);

        return run;
    }

    // --------------------------------
    // 4. 정확한 결과 비교
    // --------------------------------

    Verification verify(
        const Run& baseline,
        const Run& candidate
    )
    {
        Verification result;

        result.core =
            ConjunctionBenchmark::compare(
                baseline.item,
                candidate.item,
                {0.0, 0.0, 0.0}
            );

        result.workMatch =
            CachedAllPairsAnalyzer::sameWorkCounts(
                baseline.item.catalog.statistics,
                candidate.item.catalog.statistics
            );

        result.detailMatch =
            CachedAllPairsAnalyzer::sameEncounterDetails(
                baseline.item.catalog,
                candidate.item.catalog
            );

        result.accountingMatch =
            baseline.accountingValid &&
            candidate.accountingValid &&
            baseline.sgp4Calls ==
                candidate.sgp4Calls;

        return result;
    }

    // --------------------------------
    // 5. 개별 실행 결과 저장
    // --------------------------------

    void writeRun(
        std::ostream& out,
        std::size_t mode,
        std::size_t repetition,
        std::size_t order,
        const char* policy,
        const Run& run,
        const Verification& verification
    )
    {
        const auto& stats =
            run.item.catalog.statistics;

        const auto& report =
            run.item.report.statistics;

        const auto& parallel =
            run.parallel;

        out
            << modeNames[mode] << ','
            << policy << ','
            << parallel.pool.workerCount << ','
            << repetition << ','
            << order << ','

            << run.totalMs << ','
            << stats.totalTimeMs << ','
            << report.totalTimeMs << ','

            << run.cache.buildTimeMs << ','
            << run.cache.getPayloadBytes() << ','

            << parallel.poolConstructionMs << ','
            << parallel.poolShutdownMs << ','
            << parallel.pairPhaseWallMs << ','
            << parallel.accumulatedTaskMs << ','

            << run.sgp4Calls << ','
            << run.cache.sgp4Evaluations << ','

            << stats.coarseEvaluations << ','
            << stats.refinementEvaluations << ','
            << stats.geometryEvaluations << ','
            << stats.boundaryEvaluations << ','

            << parallel.pool.submitted << ','
            << parallel.pool.completed << ','
            << parallel.pool.peakActive << ','
            << parallel.pool.peakQueued << ','

            << report.rawEncounters << ','
            << report.mergedEncounters << ','
            << report.unresolvedCandidates << ','

            << verification.core.matched << ','
            << verification.core.different << ','
            << verification.core.leftOnly << ','
            << verification.core.rightOnly << ','

            << boolean(verification.workMatch) << ','
            << boolean(verification.detailMatch) << ','
            << boolean(verification.accountingMatch) << ','
            << boolean(verification.agrees())
            << "\r\n";
    }

    // --------------------------------
    // 6. 비교 레코드 저장
    // --------------------------------

    void writeComparison(
        const fs::path& path,
        const ComparisonResult& comparison
    )
    {
        auto out = openFile(path);

        out
            << "kind,primary_id,secondary_id,status,"
            << "sequential_time_utc,parallel_time_utc,"
            << "sequential_distance_km,parallel_distance_km"
            << "\r\n";

        for (const auto& row : comparison.rows)
        {
            const auto& record =
                row.left ? *row.left : row.right.value();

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

            out << "\r\n";
        }

        closeFile(out);
    }

    // --------------------------------
    // 7. 성능 통계 출력
    // --------------------------------

    void printTiming(
        const char* name,
        const TimingStatistics& value
    )
    {
        std::cout
            << "\n[" << name << "]\n"

            << "Mean: "
            << value.meanMs << " ms\n"

            << "Median: "
            << value.medianMs << " ms\n"

            << "Sample StdDev: "
            << value.sampleStdDevMs << " ms\n"

            << "Min / Max: "
            << value.minMs << " / "
            << value.maxMs << " ms\n";
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        // --------------------------------
        // 8. 실험 설정
        // --------------------------------

        if (argc < 4 || argc > 10)
        {
            throw std::invalid_argument(
                "Usage: parallel_all_pairs_engine "
                "<omm_csv> <start_utc> <new_output_dir> "
                "[workers] [duration_hours] "
                "[step_seconds] [threshold_km] "
                "[repetitions] [guarded|isolated]"
            );
        }

        const fs::path input = argv[1];

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const fs::path outputDir = argv[3];

        ParallelAllPairsConfig config;

        config.workerCount =
            argc >= 5
                ? integer(
                    argv[4],
                    1,
                    ThreadPool::MaxWorkers
                )
                : ThreadPool::defaultWorkerCount();

        const double hours =
            argc >= 6 ? positive(argv[5]) : 24.0;

        if (hours > 168.0)
        {
            throw std::invalid_argument(
                "Duration exceeds 168 hours"
            );
        }

        const auto end =
            TimeUtils::addMinutes(start, hours * 60.0);

        config.analysis.method =
            RefinementMethod::Bisection;

        config.analysis.search.stepSeconds =
            argc >= 7 ? positive(argv[6]) : 30.0;

        config.analysis.search.screeningThresholdKm =
            argc >= 8 ? positive(argv[7]) : 100.0;

        config.analysis.search.timeTolerance = 0.1;

        const auto repetitions =
            argc >= 9
                ? integer(argv[8], 2, 100)
                : 30;

        const std::string policy =
            argc >= 10 ? argv[9] : "guarded";

        if (policy == "guarded")
        {
            config.concurrency =
                SGP4Concurrency::Guarded;
        }
        else if (policy == "isolated")
        {
            config.concurrency =
                SGP4Concurrency::Isolated;
        }
        else
        {
            throw std::invalid_argument(
                "Invalid SGP4 concurrency policy"
            );
        }

        const ParallelAllPairsAnalyzer configCheck(
            config
        );

        // --------------------------------
        // 9. 입력 데이터 스냅샷 저장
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
            OMMParser::loadFromFile(snapshot.string());

        if (satellites.size() < 2 ||
            satellites.size() >
                config.analysis.maxSatellites)
        {
            throw std::invalid_argument(
                "Invalid satellite catalog size"
            );
        }

        // --------------------------------
        // 10. 실험 설정 기록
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
            << config.analysis.search.screeningThresholdKm
            << "\n"

            << "time_tolerance_seconds="
            << config.analysis.search.timeTolerance
            << "\n"

            << "max_payload_bytes="
            << config.maxPayloadBytes << "\n"

            << "repetitions="
            << repetitions << "\n"

            << "sgp4_policy="
            << policy << "\n"

            << "method=bisection\n"
            << "warmups_per_mode=1\n"
            << "comparison_tolerance=0\n"
            << "pool_recreated_each_run=true\n";

        closeFile(settings);

        std::cout
            << "====================================\n"
            << "     ORBIT Lab - Phase 4\n"
            << "     Parallel All-Pairs Benchmark\n"
            << "====================================\n\n"

            << "Satellites: "
            << satellites.size() << "\n"

            << "Pairs: "
            << AllPairsAnalyzer::calculatePairCount(
                satellites.size()
            ) << "\n"

            << "Hardware Thread Hint: "
            << std::thread::hardware_concurrency()
            << "\n"

            << "Workers: "
            << config.workerCount << "\n"

            << "SGP4 Policy: "
            << policy << "\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"

            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"

            << "Repetitions Per Mode: "
            << repetitions << "\n"

            << "Warmups Per Mode: 1\n";

        // --------------------------------
        // 11. Warm-up 및 기준 결과 확보
        // --------------------------------

        const auto reference = execute(
            0, satellites, start, end, config
        );

        {
            const auto warmup = execute(
                1, satellites, start, end, config
            );

            if (!verify(reference, warmup).agrees())
            {
                throw std::logic_error(
                    "Warm-up result validation failed"
                );
            }
        }

        // --------------------------------
        // 12. 반복 측정 파일 준비
        // --------------------------------

        auto csv = openFile(
            outputDir / "benchmark_results.csv"
        );

        csv
            << "mode,sgp4_policy,workers,repetition,"
            << "execution_order,total_ms,analysis_ms,"
            << "postprocessing_ms,cache_build_ms,"
            << "cache_payload_bytes,pool_construction_ms,"
            << "pool_shutdown_ms,pair_phase_wall_ms,"
            << "accumulated_task_ms,actual_sgp4_calls,"
            << "cache_sgp4_calls,coarse_pair_evaluations,"
            << "refinement_pair_evaluations,"
            << "geometry_pair_evaluations,"
            << "boundary_pair_evaluations,"
            << "submitted,completed,peak_active,peak_queued,"
            << "raw,merged,unresolved,"
            << "matched,different,left_only,right_only,"
            << "work_match,detail_match,accounting_match,"
            << "agrees\r\n";

        std::array<std::vector<double>, 2>
            times;

        std::array<std::size_t, 2>
            passed{0, 0};

        Run firstParallel;

        Verification firstComparison;

        std::size_t executionOrder = 0;

        // --------------------------------
        // 13. 반복 벤치마크
        // --------------------------------

        for (std::size_t r = 0;
             r < repetitions;
             ++r)
        {
            for (std::size_t position = 0;
                 position < 2;
                 ++position)
            {
                // 실행 순서 교대
                const auto mode =
                    (r + position) % 2;

                const auto run = execute(
                    mode,
                    satellites,
                    start,
                    end,
                    config
                );

                times[mode].push_back(run.totalMs);

                // 측정 시간 외부에서 검증
                const auto verification =
                    verify(reference, run);

                if (verification.agrees())
                {
                    ++passed[mode];
                }
                else
                {
                    std::cerr
                        << "[VALIDATION FAILED] "
                        << modeNames[mode]
                        << ", repetition "
                        << r + 1
                        << "\n";
                }

                writeRun(
                    csv,
                    mode,
                    r + 1,
                    ++executionOrder,
                    mode == 0 ? "n/a" : policy.c_str(),
                    run,
                    verification
                );

                if (r == 0 && mode == 1)
                {
                    firstParallel = run;
                    firstComparison = verification;
                }
            }
        }

        closeFile(csv);

        // --------------------------------
        // 14. 실행 시간 통계
        // --------------------------------

        const std::array<TimingStatistics, 2>
            timing{
                ConjunctionBenchmark::summarize(
                    times[0]
                ),
                ConjunctionBenchmark::summarize(
                    times[1]
                )
            };

        auto summary = openFile(
            outputDir / "benchmark_statistics.csv"
        );

        summary
            << "mode,workers,sgp4_policy,repetitions,"
            << "mean_ms,median_ms,sample_stddev_ms,"
            << "min_ms,max_ms,passed_runs\r\n";

        for (std::size_t mode = 0;
             mode < 2;
             ++mode)
        {
            const auto& t = timing[mode];

            summary
                << modeNames[mode] << ','
                << (
                    mode == 0
                        ? 0 : config.workerCount
                ) << ','
                << (
                    mode == 0
                        ? "n/a" : policy.c_str()
                ) << ','
                << repetitions << ','
                << t.meanMs << ','
                << t.medianMs << ','
                << t.sampleStdDevMs << ','
                << t.minMs << ','
                << t.maxMs << ','
                << passed[mode] << "\r\n";
        }

        closeFile(summary);

        writeComparison(
            outputDir / "comparison_records.csv",
            firstComparison.core
        );

        printTiming(
            "CACHED SEQUENTIAL",
            timing[0]
        );

        printTiming(
            "CACHED PARALLEL",
            timing[1]
        );

        // --------------------------------
        // 15. 병렬 성능 평가
        // --------------------------------

        std::cout << "\n[PERFORMANCE]\n";

        if (timing[1].meanMs > 0.0)
        {
            const double speedup =
                timing[0].meanMs / timing[1].meanMs;

            std::cout
                << "Mean Parallel Speedup: "
                << speedup << " x\n"

                << "Parallel Efficiency: "
                << speedup /
                   static_cast<double>(
                       config.workerCount
                   ) * 100.0
                << " %\n";
        }

        if (timing[0].meanMs > 0.0)
        {
            std::cout
                << "Mean Time Reduction: "
                << (
                    1.0 -
                    timing[1].meanMs /
                    timing[0].meanMs
                ) * 100.0
                << " %\n";
        }

        // --------------------------------
        // 16. ThreadPool 통계
        // --------------------------------

        const auto& p =
            firstParallel.parallel;

        std::cout
            << "\n[PARALLEL STATISTICS - FIRST RUN]\n"

            << "Pair Tasks: "
            << p.pairTasks << "\n"

            << "Submitted: "
            << p.pool.submitted << "\n"

            << "Completed: "
            << p.pool.completed << "\n"

            << "Peak Active: "
            << p.pool.peakActive << "\n"

            << "Peak Queued: "
            << p.pool.peakQueued << "\n"

            << "Cache Build: "
            << firstParallel.cache.buildTimeMs
            << " ms\n"

            << "Pool Construction: "
            << p.poolConstructionMs << " ms\n"

            << "Pool Shutdown: "
            << p.poolShutdownMs << " ms\n"

            << "Pair Phase Wall Time: "
            << p.pairPhaseWallMs << " ms\n"

            << "Accumulated Task Time: "
            << p.accumulatedTaskMs << " ms\n";

        // --------------------------------
        // 17. SGP4 호출량 및 이벤트 수
        // --------------------------------

        const auto& report =
            firstParallel.item.report.statistics;

        std::cout
            << "\n[SGP4 STATISTICS]\n"

            << "Sequential Cached SGP4 Calls: "
            << reference.sgp4Calls << "\n"

            << "Parallel Cached SGP4 Calls: "
            << firstParallel.sgp4Calls << "\n"

            << "Cached States: "
            << firstParallel.cache.stateCount << "\n"

            << "Cache Payload MiB: "
            << firstParallel.cache.getPayloadMiB()
            << "\n"

            << "\n[ENCOUNTER STATISTICS]\n"

            << "Raw Encounters: "
            << report.rawEncounters << "\n"

            << "Merged Encounters: "
            << report.mergedEncounters << "\n"

            << "Unresolved Candidates: "
            << report.unresolvedCandidates << "\n";

        // --------------------------------
        // 18. 최종 검증
        // --------------------------------

        const auto& comparison =
            firstComparison.core;

        const bool allPassed =
            passed[0] == repetitions &&
            passed[1] == repetitions;

        std::cout
            << "\n[EXACT COMPARISON]\n"

            << "Matched Records: "
            << comparison.matched << "\n"

            << "Different Records: "
            << comparison.different << "\n"

            << "Sequential Only: "
            << comparison.leftOnly << "\n"

            << "Parallel Only: "
            << comparison.rightOnly << "\n"

            << "Work Count Agreement: "
            << (
                firstComparison.workMatch
                    ? "PASS" : "FAIL"
            ) << "\n"

            << "Encounter Detail Agreement: "
            << (
                firstComparison.detailMatch
                    ? "PASS" : "FAIL"
            ) << "\n"

            << "SGP4 Accounting: "
            << (
                firstComparison.accountingMatch
                    ? "PASS" : "FAIL"
            ) << "\n"

            << "\n[REPEAT VALIDATION]\n"

            << "Sequential: "
            << passed[0] << " / "
            << repetitions << "\n"

            << "Parallel: "
            << passed[1] << " / "
            << repetitions << "\n"

            << "Overall Validation: "
            << (allPassed ? "PASS" : "FAIL")
            << "\n"

            << "Export: SUCCESS\n"

            << "Output Directory: "
            << outputDir.string() << "\n";

        std::cout
            << "\nNOTE: Cache construction and pool "
            << "construction/shutdown are included.\n"

            << "Accumulated task time is not wall time.\n"

            << "Guarded mode serializes direct SGP4 calls "
            << "within the parallel analyzer.\n"

            << "This is not a collision probability model.\n";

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