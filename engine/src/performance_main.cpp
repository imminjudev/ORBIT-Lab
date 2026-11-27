#include "optimization/PerformanceBenchmark.hpp"
#include "optimization/PerformanceReportExporter.hpp"

#include "satellite/OMMParser.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace orbit;

namespace
{
    namespace fs = std::filesystem;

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

    void printOptional(
        const std::optional<double>& value
    )
    {
        if (value)
        {
            std::cout << *value;
        }
        else
        {
            std::cout << "n/a";
        }
    }

    void printStatistics(
        const PerformanceBenchmarkResult& result
    )
    {
        for (const auto& s : result.statistics)
        {
            const auto& t = s.timing;

            std::cout
                << "\n["
                << PerformanceBenchmark::modeName(s.mode)
                << "]\n"

                << "Workers: "
                << s.workers << "\n"

                << "Mean: "
                << t.meanMs << " ms\n"

                << "Median: "
                << t.medianMs << " ms\n"

                << "Sample StdDev: "
                << t.sampleStdDevMs << " ms\n"

                << "Min: "
                << t.minMs << " ms\n"

                << "Max: "
                << t.maxMs << " ms\n"

                << "Mean Cache Build: "
                << s.meanCacheBuildMs << " ms\n"

                << "Mean Screening: "
                << s.meanScreeningMs << " ms\n";

            std::cout << "Speedup vs Sequential: ";
            printOptional(s.speedupVsSequential);
            std::cout << " x\n";

            std::cout << "Time Reduction: ";
            printOptional(s.timeReductionPercent);
            std::cout << " %\n";

            std::cout << "Speedup vs Cached: ";
            printOptional(s.speedupVsCached);
            std::cout << " x\n";

            std::cout << "Parallel Efficiency: ";
            printOptional(s.parallelEfficiencyPercent);
            std::cout << " %\n";

            std::cout
                << "SGP4 Reduction: "
                << s.sgp4ReductionPercent << " %\n"

                << "Pair Reduction: "
                << s.pairReductionPercent << " %\n"

                << "Passed Runs: "
                << s.passedRuns << " / "
                << result.config.repetitions << "\n";
        }
    }

    void printWork(
        const PerformanceBenchmarkResult& result
    )
    {
        std::cout << "\n[WORK SUMMARY]\n";

        // 엔진당 첫 번째 측정 실행의 작업량 출력.
        for (const auto& run : result.runs)
        {
            if (run.repetition != 1)
            {
                continue;
            }

            std::cout
                << "\nMode: "
                << PerformanceBenchmark::modeName(run.mode)
                << "\n"

                << "Analyzed Pairs: "
                << run.analyzedPairs << "\n"

                << "Pruned Pairs: "
                << run.prunedPairs << "\n"

                << "Actual SGP4 Calls: "
                << run.actualSGP4Calls << "\n"

                << "Cache SGP4 Calls: "
                << run.cacheSGP4Calls << "\n"

                << "Coarse Evaluations: "
                << run.coarseEvaluations << "\n"

                << "Refinement Evaluations: "
                << run.refinementEvaluations << "\n"

                << "Screening Distance Checks: "
                << run.screeningDistanceChecks << "\n"

                << "Screening Cell Lookups: "
                << run.screeningCellLookups << "\n"

                << "Cache Payload Bytes: "
                << run.cachePayloadBytes << "\n"

                << "Cache Reserved Bytes: "
                << run.cacheReservedBytes << "\n"

                << "Submitted Tasks: "
                << run.submitted << "\n"

                << "Completed Tasks: "
                << run.completed << "\n"

                << "Peak Active: "
                << run.peakActive << "\n"

                << "Raw Encounters: "
                << run.raw << "\n"

                << "Merged Encounters: "
                << run.merged << "\n"

                << "Unresolved Candidates: "
                << run.unresolved << "\n"

                << "Matched Records: "
                << run.matchedRecords << "\n"

                << "Expected Missing Summaries: "
                << run.expectedMissingSummaries << "\n"

                << "Missing Unresolved: "
                << run.missingUnresolved << "\n"

                << "Unexpected Differences: "
                << run.unexpectedDifferences << "\n"

                << "Fallback: "
                << (run.fallback ? "true" : "false")
                << "\n"

                << "Validation: "
                << (run.passed() ? "PASS" : "FAIL")
                << "\n";
        }
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        if (argc < 4 || argc > 11)
        {
            throw std::invalid_argument(
                "Usage: performance_engine "
                "<omm_csv> <start_utc> <new_output_dir> "
                "[workers] [duration_hours] "
                "[step_seconds] [threshold_km] "
                "[repetitions] [speed_bound_km_s|none] "
                "[max_load_factor]"
            );
        }

        const fs::path input = argv[1];

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const fs::path output = argv[3];

        PerformanceBenchmarkConfig config;

        config.workerCount =
            argc >= 5
                ? integer(
                    argv[4], 1, ThreadPool::MaxWorkers
                )
                : 12;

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

        config.analysis.maxSatellites = 100;

        config.repetitions =
            argc >= 9
                ? integer(argv[8], 2, 100)
                : 30;

        if (argc >= 10)
        {
            const std::string bound = argv[9];

            if (bound == "none")
            {
                config.assumedMaxSpeedKmS.reset();
            }
            else
            {
                config.assumedMaxSpeedKmS =
                    positive(bound);
            }
        }

        if (argc >= 11)
        {
            const double load = positive(argv[10]);

            if (load < 0.25 || load > 2.0)
            {
                throw std::invalid_argument(
                    "Load factor must be between 0.25 and 2.0"
                );
            }

            config.maxLoadFactor =
                static_cast<float>(load);
        }

        const PerformanceBenchmark benchmark(config);

        // 기존 실험 결과 덮어쓰기 방지.
        if (fs::exists(output))
        {
            throw std::runtime_error(
                "Output directory already exists"
            );
        }

        if (!fs::create_directories(output))
        {
            throw std::runtime_error(
                "Cannot create output directory"
            );
        }

        const auto snapshot =
            output / "input_omm.csv";

        fs::copy_file(input, snapshot);

        const auto satellites =
            OMMParser::loadFromFile(snapshot.string());

        std::cout
            << "====================================\n"
            << "       ORBIT Lab - Phase 4\n"
            << "       Performance Benchmark\n"
            << "====================================\n\n"

            << "Satellites: "
            << satellites.size() << "\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"

            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"

            << "Workers: "
            << config.workerCount << "\n"

            << "Step Seconds: "
            << config.analysis.search.stepSeconds
            << "\n"

            << "Threshold Km: "
            << config.analysis.search.screeningThresholdKm
            << "\n"

            << "Assumed Speed Bound: ";

        printOptional(config.assumedMaxSpeedKmS);

        std::cout
            << " km/s\n"

            << "Maximum Load Factor: "
            << config.maxLoadFactor << "\n"

            << "Repetitions Per Mode: "
            << config.repetitions << "\n"

            << "Measured Runs: "
            << config.repetitions * PerformanceModeCount
            << "\n"

            << "Warmups Per Mode: 1\n"

            << "Starting benchmark..."
            << std::endl;

        const auto result = benchmark.run(
            satellites, start, end
        );

        PerformanceReportExporter::writeReports(
            output,
            result
        );

        printStatistics(result);
        printWork(result);

        std::size_t passed = 0;

        for (const auto& run : result.runs)
        {
            if (run.passed())
            {
                ++passed;
            }
        }

        std::cout
            << "\n====================================\n"
            << "       FINAL VALIDATION\n"
            << "====================================\n"

            << "Passed Runs: "
            << passed << " / "
            << result.runs.size() << "\n"

            << "Overall Validation: "
            << (result.allPassed ? "PASS" : "FAIL")
            << "\n"

            << "Output Directory: "
            << output.string() << "\n"

            << "\nNOTE: Cache payload does not represent "
            << "total process memory usage.\n"

            << "SGP4 counts represent tracked propagation "
            << "evaluations, not initialization internals.\n"

            << "Spatial-temporal screening uses an assumed "
            << "continuous speed bound.\n"

            << "Pruned pair summaries are not computed.\n"

            << "This benchmark is not collision "
            << "probability analysis.\n";

        return result.allPassed ? 0 : 1;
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