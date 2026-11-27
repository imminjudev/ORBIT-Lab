#include <iostream>
#include <iomanip>
#include <fstream>
#include <filesystem>
#include <vector>
#include <array>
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

#include "optimization/CachedAllPairsAnalyzer.hpp"

using namespace orbit;

namespace
{
    namespace fs = std::filesystem;

    using Clock = std::chrono::steady_clock;

    constexpr std::array<const char*, 2> modeNames{
        "sequential",
        "cached"
    };

    struct Run
    {
        BenchmarkCase item;

        CacheStatistics cache;

        std::uint64_t sgp4Calls{0};

        double totalMs{0.0};

        bool accountingValid{true};
    };

    struct Verification
    {
        ComparisonResult core;

        bool workCountsMatch{false};
        bool encounterDetailsMatch{false};
        bool accountingValid{false};

        bool agrees() const
        {
            return core.agrees() &&
                   workCountsMatch &&
                   encounterDetailsMatch &&
                   accountingValid;
        }
    };

    // --------------------------------
    // 1. 시간 측정 함수
    // --------------------------------

    double elapsedMs(
        const Clock::time_point& start
    )
    {
        return std::chrono::duration<double, std::milli>(
            Clock::now() - start
        ).count();
    }

    // --------------------------------
    // 2. 명령줄 인자 검증
    // --------------------------------

    double positive(
        const std::string& text
    )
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

    std::size_t repetitionCount(
        const std::string& text
    )
    {
        if (text.empty())
        {
            throw std::invalid_argument(
                "Empty repetition count"
            );
        }

        for (const char c : text)
        {
            if (c < '0' || c > '9')
            {
                throw std::invalid_argument(
                    "Invalid repetition count"
                );
            }
        }

        const auto count =
            std::stoull(text);

        if (count < 2 || count > 100)
        {
            throw std::invalid_argument(
                "Require 2-100 repetitions"
            );
        }

        return static_cast<std::size_t>(
            count
        );
    }

    const char* boolean(bool value)
    {
        return value ? "true" : "false";
    }

    // --------------------------------
    // 3. CSV 파일 열기
    // --------------------------------

    std::ofstream openCSV(
        const fs::path& path
    )
    {
        std::ofstream out(
            path,
            std::ios::binary |
            std::ios::trunc
        );

        out.imbue(
            std::locale::classic()
        );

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

    void closeCSV(
        std::ofstream& out
    )
    {
        out.close();

        if (!out)
        {
            throw std::runtime_error(
                "CSV write failed"
            );
        }
    }

    // --------------------------------
    // 4. 단일 전체 분석 실행
    // --------------------------------

    Run execute(
        std::size_t mode,
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const AllPairsConfig& config
    )
    {
        Run run;

        const auto begin =
            Clock::now();

        if (mode == 0)
        {
            // 기존 순차 엔진
            const AllPairsAnalyzer analyzer(
                config
            );

            run.item.catalog =
                analyzer.analyze(
                    satellites,
                    start,
                    end
                );

            run.sgp4Calls =
                run.item.catalog.statistics
                    .getTotalSGP4Evaluations();
        }
        else
        {
            // 최적화 엔진
            const CachedAllPairsAnalyzer analyzer(
                config
            );

            auto result =
                analyzer.analyze(
                    satellites,
                    start,
                    end
                );

            run.sgp4Calls =
                result.getActualSGP4Calls();

            run.cache =
                result.cacheStatistics;

            run.accountingValid =
                CachedAllPairsAnalyzer::validateAccounting(
                    result
                );

            run.item.catalog =
                std::move(result.catalog);
        }

        // 두 방식 모두 동일한 후처리 수행
        const ConjunctionRiskClassifier classifier;

        run.item.report =
            classifier.generate(
                run.item.catalog
            );

        run.totalMs =
            elapsedMs(begin);

        return run;
    }

    // --------------------------------
    // 5. 기준 결과와 정확한 일치 검사
    // --------------------------------

    Verification verify(
        const Run& baseline,
        const Run& candidate,
        bool cachedMode
    )
    {
        Verification result;

        result.core =
            ConjunctionBenchmark::compare(
                baseline.item,
                candidate.item,
                {0.0, 0.0, 0.0}
            );

        result.workCountsMatch =
            CachedAllPairsAnalyzer::sameWorkCounts(
                baseline.item.catalog.statistics,
                candidate.item.catalog.statistics
            );

        result.encounterDetailsMatch =
            CachedAllPairsAnalyzer::sameEncounterDetails(
                baseline.item.catalog,
                candidate.item.catalog
            );

        if (cachedMode)
        {
            const auto& stats =
                candidate.item.catalog.statistics;

            const auto expected =
                candidate.cache.sgp4Evaluations +
                2ULL * (
                    stats.refinementEvaluations +
                    stats.geometryEvaluations +
                    stats.boundaryEvaluations
                );

            result.accountingValid =
                candidate.accountingValid &&
                candidate.sgp4Calls == expected;
        }
        else
        {
            result.accountingValid =
                candidate.sgp4Calls ==
                    baseline.sgp4Calls;
        }

        return result;
    }

    // --------------------------------
    // 6. 개별 반복 실행 기록
    // --------------------------------

    void writeRun(
        std::ostream& out,
        std::size_t mode,
        std::size_t repetition,
        std::size_t executionOrder,
        const Run& run,
        const Verification& verification
    )
    {
        const auto& stats =
            run.item.catalog.statistics;

        const auto& report =
            run.item.report.statistics;

        out
            << modeNames[mode] << ','
            << repetition << ','
            << executionOrder << ','

            << run.totalMs << ','
            << stats.totalTimeMs << ','
            << report.totalTimeMs << ','

            << run.cache.buildTimeMs << ','
            << run.cache.getPayloadBytes() << ','

            << run.sgp4Calls << ','
            << run.cache.sgp4Evaluations << ','

            << stats.coarseEvaluations << ','
            << stats.refinementEvaluations << ','
            << stats.geometryEvaluations << ','
            << stats.boundaryEvaluations << ','

            << report.rawEncounters << ','
            << report.mergedEncounters << ','
            << report.unresolvedCandidates << ','

            << verification.core.matched << ','
            << verification.core.different << ','
            << verification.core.leftOnly << ','
            << verification.core.rightOnly << ','

            << boolean(
                verification.workCountsMatch
            ) << ','

            << boolean(
                verification.encounterDetailsMatch
            ) << ','

            << boolean(
                verification.accountingValid
            ) << ','

            << boolean(
                verification.agrees()
            ) << "\r\n";
    }

    // --------------------------------
    // 7. 개별 비교 레코드 저장
    // --------------------------------

    void writeComparisonRecords(
        const fs::path& path,
        const ComparisonResult& comparison
    )
    {
        auto out = openCSV(path);

        out
            << "kind,primary_id,secondary_id,status,"
            << "sequential_time_utc,cached_time_utc,"
            << "sequential_distance_km,cached_distance_km"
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

            out << "\r\n";
        }

        closeCSV(out);
    }

    // --------------------------------
    // 8. 통계 출력
    // --------------------------------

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

            << "Min / Max: "
            << timing.minMs << " / "
            << timing.maxMs << " ms\n";
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        if (argc < 4 || argc > 8)
        {
            throw std::invalid_argument(
                "Usage: cached_all_pairs_engine "
                "<omm_csv> <start_utc> <new_output_dir> "
                "[duration_hours] [step_seconds] "
                "[threshold_km] [repetitions]"
            );
        }

        // --------------------------------
        // 9. 실험 설정
        // --------------------------------

        const fs::path inputPath =
            argv[1];

        const auto start =
            TimeUtils::parseISO8601(
                argv[2]
            );

        const fs::path outputDir =
            argv[3];

        const double hours =
            argc >= 5
                ? positive(argv[4])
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

        AllPairsConfig config;

        config.method =
            RefinementMethod::Bisection;

        config.search.stepSeconds =
            argc >= 6
                ? positive(argv[5])
                : 30.0;

        config.search.screeningThresholdKm =
            argc >= 7
                ? positive(argv[6])
                : 100.0;

        config.search.timeTolerance = 0.1;

        const std::size_t repetitions =
            argc >= 8
                ? repetitionCount(argv[7])
                : 30;

        // 입력 설정 사전 검증
        const CachedAllPairsAnalyzer configCheck(
            config
        );

        // --------------------------------
        // 10. 입력 스냅샷 보존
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

        fs::copy_file(
            inputPath,
            snapshot
        );

        const auto satellites =
            OMMParser::loadFromFile(
                snapshot.string()
            );

        if (satellites.size() < 2 ||
            satellites.size() > config.maxSatellites)
        {
            throw std::invalid_argument(
                "Invalid satellite catalog size"
            );
        }

        // --------------------------------
        // 11. 실험 설정 출력
        // --------------------------------

        std::cout
            << "====================================\n"
            << "      ORBIT Lab - Phase 4\n"
            << "      Cached All-Pairs Benchmark\n"
            << "====================================\n\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start)
            << "\n"

            << "End UTC: "
            << TimeUtils::toISO8601(end)
            << "\n"

            << "Satellites: "
            << satellites.size()
            << "\n"

            << "Pairs: "
            << AllPairsAnalyzer::calculatePairCount(
                satellites.size()
            )
            << "\n"

            << "Refinement: Bisection with fallback\n"

            << "Step: "
            << config.search.stepSeconds
            << " sec\n"

            << "Threshold: "
            << config.search.screeningThresholdKm
            << " km\n"

            << "Repetitions Per Mode: "
            << repetitions
            << "\n"

            << "Warmups Per Mode: 1\n"

            << "Comparison Tolerance: Exact (0)\n";

        // --------------------------------
        // 12. Warm-up
        // --------------------------------

        for (std::size_t mode = 0;
             mode < 2;
             ++mode)
        {
            const auto warmup =
                execute(
                    mode,
                    satellites,
                    start,
                    end,
                    config
                );

            if (!warmup.accountingValid)
            {
                throw std::logic_error(
                    "Warm-up accounting failed"
                );
            }
        }

        // --------------------------------
        // 13. 벤치마크 출력 파일 준비
        // --------------------------------

        auto csv = openCSV(
            outputDir / "benchmark_results.csv"
        );

        csv
            << "mode,repetition,execution_order,"
            << "total_ms,analysis_ms,postprocessing_ms,"
            << "cache_build_ms,cache_payload_bytes,"
            << "actual_sgp4_calls,cache_build_sgp4_calls,"
            << "coarse_pair_evaluations,"
            << "refinement_pair_evaluations,"
            << "geometry_pair_evaluations,"
            << "boundary_pair_evaluations,"
            << "raw,merged,unresolved,"
            << "matched,different,left_only,right_only,"
            << "work_counts_match,encounter_details_match,"
            << "accounting_valid,agrees\r\n";

        std::array<std::vector<double>, 2>
            timingSamples;

        for (auto& samples : timingSamples)
        {
            samples.reserve(repetitions);
        }

        // 첫 번째 순차 분석을 기준 결과로 보존
        Run reference;

        // 최초 캐싱 분석 정보
        Run cachedReference;

        Verification firstComparison;

        bool allPassed = true;

        std::size_t executionOrder = 0;

        std::array<std::size_t, 2>
            passedRuns{0, 0};

        // --------------------------------
        // 14. 반복 벤치마크
        // --------------------------------

        for (std::size_t repetition = 0;
             repetition < repetitions;
             ++repetition)
        {
            std::array<Run, 2> runs;

            std::array<std::size_t, 2> order{};

            // 실행 순서 교대
            for (std::size_t position = 0;
                 position < 2;
                 ++position)
            {
                const std::size_t mode =
                    (position + repetition) % 2;

                runs[mode] =
                    execute(
                        mode,
                        satellites,
                        start,
                        end,
                        config
                    );

                order[mode] =
                    ++executionOrder;

                timingSamples[mode].push_back(
                    runs[mode].totalMs
                );
            }

            // 첫 번째 결과를 반복 검증 기준으로 설정
            if (repetition == 0)
            {
                reference = runs[0];

                cachedReference = runs[1];
            }

            // 검증과 파일 저장은 측정 시간 밖에서 수행
            for (std::size_t position = 0;
                 position < 2;
                 ++position)
            {
                const std::size_t mode =
                    (position + repetition) % 2;

                auto verification =
                    verify(
                        reference,
                        runs[mode],
                        mode == 1
                    );

                if (mode == 1)
                {
                    verification.accountingValid =
                        verification.accountingValid &&
                        runs[mode].sgp4Calls ==
                            cachedReference.sgp4Calls;
                }

                if (repetition == 0 && mode == 1)
                {
                    firstComparison =
                        verification;
                }

                if (verification.agrees())
                {
                    ++passedRuns[mode];
                }
                else
                {
                    allPassed = false;

                    std::cerr
                        << "[VALIDATION FAILED] "
                        << modeNames[mode]
                        << ", repetition "
                        << repetition + 1
                        << "\n";
                }

                writeRun(
                    csv,
                    mode,
                    repetition + 1,
                    order[mode],
                    runs[mode],
                    verification
                );
            }
        }

        closeCSV(csv);

        // --------------------------------
        // 15. 반복 측정 통계 계산
        // --------------------------------

        const std::array<TimingStatistics, 2>
            timing{
                ConjunctionBenchmark::summarize(
                    timingSamples[0]
                ),
                ConjunctionBenchmark::summarize(
                    timingSamples[1]
                )
            };

        auto statisticsCSV = openCSV(
            outputDir / "benchmark_statistics.csv"
        );

        statisticsCSV
            << "mode,repetitions,mean_ms,median_ms,"
            << "sample_stddev_ms,min_ms,max_ms,"
            << "passed_runs\r\n";

        for (std::size_t mode = 0;
             mode < 2;
             ++mode)
        {
            const auto& value =
                timing[mode];

            statisticsCSV
                << modeNames[mode] << ','
                << repetitions << ','
                << value.meanMs << ','
                << value.medianMs << ','
                << value.sampleStdDevMs << ','
                << value.minMs << ','
                << value.maxMs << ','
                << passedRuns[mode] << "\r\n";
        }

        closeCSV(statisticsCSV);

        writeComparisonRecords(
            outputDir / "comparison_records.csv",
            firstComparison.core
        );

        // --------------------------------
        // 16. 성능 및 호출량 출력
        // --------------------------------

        printTiming(
            "SEQUENTIAL ALL-PAIRS",
            timing[0]
        );

        printTiming(
            "CACHED ALL-PAIRS",
            timing[1]
        );

        const auto before =
            reference.sgp4Calls;

        const auto after =
            cachedReference.sgp4Calls;

        const auto& cache =
            cachedReference.cache;

        std::cout
            << "\n[SGP4 STATISTICS]\n"

            << "Sequential SGP4 Calls: "
            << before << "\n"

            << "Cache Build SGP4 Calls: "
            << cache.sgp4Evaluations << "\n"

            << "Direct SGP4 Calls After Cache: "
            << after - cache.sgp4Evaluations
            << "\n"

            << "Actual Cached SGP4 Calls: "
            << after << "\n";

        if (before >= after)
        {
            std::cout
                << "Eliminated SGP4 Calls: "
                << before - after << "\n";
        }

        if (before > 0)
        {
            std::cout
                << "SGP4 Call Reduction: "
                << (
                    1.0 -
                    static_cast<double>(after) /
                    static_cast<double>(before)
                ) * 100.0
                << " %\n";
        }

        std::cout
            << "\n[CACHE STATISTICS]\n"

            << "Cached States: "
            << cache.stateCount << "\n"

            << "Payload Bytes: "
            << cache.getPayloadBytes()
            << "\n"

            << "Payload MiB: "
            << cache.getPayloadMiB()
            << "\n"

            << "First Measured Cache Build: "
            << cache.buildTimeMs
            << " ms\n";

        std::cout
            << "\n[PERFORMANCE]\n";

        if (timing[1].meanMs > 0.0)
        {
            std::cout
                << "Mean End-to-End Speedup: "
                << timing[0].meanMs /
                   timing[1].meanMs
                << " x\n";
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
        // 17. 결과 비교
        // --------------------------------

        const auto& comparison =
            firstComparison.core;

        const auto& report =
            cachedReference.item.report.statistics;

        std::cout
            << "\n[ENCOUNTER STATISTICS]\n"

            << "Raw Encounters: "
            << report.rawEncounters << "\n"

            << "Merged Encounters: "
            << report.mergedEncounters << "\n"

            << "Unresolved Candidates: "
            << report.unresolvedCandidates << "\n";

        std::cout
            << "\n[EXACT COMPARISON]\n"

            << "Matched Records: "
            << comparison.matched << "\n"

            << "Different Records: "
            << comparison.different << "\n"

            << "Sequential Only: "
            << comparison.leftOnly << "\n"

            << "Cached Only: "
            << comparison.rightOnly << "\n"

            << "Work Count Agreement: "
            << (
                firstComparison.workCountsMatch
                    ? "PASS" : "FAIL"
            ) << "\n"

            << "Encounter Detail Agreement: "
            << (
                firstComparison.encounterDetailsMatch
                    ? "PASS" : "FAIL"
            ) << "\n"

            << "SGP4 Accounting: "
            << (
                firstComparison.accountingValid
                    ? "PASS" : "FAIL"
            ) << "\n";

        std::cout
            << "\n[REPEAT VALIDATION]\n"

            << "Sequential: "
            << passedRuns[0]
            << " / "
            << repetitions << "\n"

            << "Cached: "
            << passedRuns[1]
            << " / "
            << repetitions << "\n"

            << "Overall Validation: "
            << (allPassed ? "PASS" : "FAIL")
            << "\n"

            << "Export: SUCCESS\n"

            << "Output Directory: "
            << outputDir.string()
            << "\n";

        std::cout
            << "\nNOTE: Both modes use the same refinement method.\n"
            << "The cached mode includes cache construction cost.\n"
            << "Result verification and CSV writes are not timed.\n"
            << "This analysis does not calculate collision probability.\n";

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