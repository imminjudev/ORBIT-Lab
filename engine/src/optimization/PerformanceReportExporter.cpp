#include "optimization/PerformanceReportExporter.hpp"

#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>

namespace orbit
{
    namespace
    {
        namespace fs = std::filesystem;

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
                    "Performance report write failed"
                );
            }
        }

        const char* boolean(bool value)
        {
            return value ? "true" : "false";
        }

        void optionalCsv(
            std::ostream& out,
            const std::optional<double>& value
        )
        {
            if (value)
            {
                out << *value;
            }
        }

        void optionalJson(
            std::ostream& out,
            const std::optional<double>& value
        )
        {
            if (value)
            {
                out << *value;
            }
            else
            {
                out << "null";
            }
        }

        // ====================================
        // 1. 개별 반복 실행 CSV
        // ====================================

        void writeRuns(
            const fs::path& path,
            const PerformanceBenchmarkResult& result
        )
        {
            auto out = openFile(path);

            out
                << "mode,repetition,execution_order,workers,"
                << "total_ms,analysis_ms,postprocessing_ms,"
                << "cache_build_ms,screening_ms,"
                << "cache_payload_bytes,cache_reserved_bytes,"
                << "total_pairs,analyzed_pairs,pruned_pairs,"
                << "actual_sgp4_calls,cache_sgp4_calls,"
                << "coarse_evaluations,refinement_evaluations,"
                << "geometry_evaluations,boundary_evaluations,"
                << "screening_distance_checks,screening_cell_lookups,"
                << "submitted,completed,peak_active,"
                << "raw,merged,unresolved,"
                << "matched_records,expected_missing_summaries,"
                << "missing_unresolved,unexpected_differences,"
                << "fallback,accounting_valid,baseline_agrees,"
                << "repeat_agrees,candidate_agreement,passed"
                << "\r\n";

            for (const auto& r : result.runs)
            {
                out
                    << PerformanceBenchmark::modeName(r.mode) << ','
                    << r.repetition << ','
                    << r.executionOrder << ','
                    << r.workers << ','

                    << r.totalMs << ','
                    << r.analysisMs << ','
                    << r.postprocessingMs << ','
                    << r.cacheBuildMs << ','
                    << r.screeningMs << ','

                    << r.cachePayloadBytes << ','
                    << r.cacheReservedBytes << ','

                    << r.totalPairs << ','
                    << r.analyzedPairs << ','
                    << r.prunedPairs << ','

                    << r.actualSGP4Calls << ','
                    << r.cacheSGP4Calls << ','

                    << r.coarseEvaluations << ','
                    << r.refinementEvaluations << ','
                    << r.geometryEvaluations << ','
                    << r.boundaryEvaluations << ','

                    << r.screeningDistanceChecks << ','
                    << r.screeningCellLookups << ','

                    << r.submitted << ','
                    << r.completed << ','
                    << r.peakActive << ','

                    << r.raw << ','
                    << r.merged << ','
                    << r.unresolved << ','

                    << r.matchedRecords << ','
                    << r.expectedMissingSummaries << ','
                    << r.missingUnresolved << ','
                    << r.unexpectedDifferences << ','

                    << boolean(r.fallback) << ','
                    << boolean(r.accountingValid) << ','
                    << boolean(r.baselineAgrees) << ','
                    << boolean(r.repeatAgrees) << ','
                    << boolean(r.candidateAgreement) << ','
                    << boolean(r.passed())
                    << "\r\n";
            }

            closeFile(out);
        }

        // ====================================
        // 2. 엔진별 요약 통계 CSV
        // ====================================

        void writeStatistics(
            const fs::path& path,
            const PerformanceBenchmarkResult& result
        )
        {
            auto out = openFile(path);

            out
                << "mode,workers,repetitions,"
                << "mean_ms,median_ms,sample_stddev_ms,"
                << "min_ms,max_ms,"
                << "mean_cache_build_ms,mean_screening_ms,"
                << "speedup_vs_sequential,time_reduction_percent,"
                << "speedup_vs_cached,parallel_efficiency_percent,"
                << "sgp4_reduction_percent,pair_reduction_percent,"
                << "passed_runs"
                << "\r\n";

            for (const auto& s : result.statistics)
            {
                const auto& t = s.timing;

                out
                    << PerformanceBenchmark::modeName(s.mode) << ','
                    << s.workers << ','
                    << result.config.repetitions << ','

                    << t.meanMs << ','
                    << t.medianMs << ','
                    << t.sampleStdDevMs << ','
                    << t.minMs << ','
                    << t.maxMs << ','

                    << s.meanCacheBuildMs << ','
                    << s.meanScreeningMs << ',';

                optionalCsv(out, s.speedupVsSequential);
                out << ',';

                optionalCsv(out, s.timeReductionPercent);
                out << ',';

                optionalCsv(out, s.speedupVsCached);
                out << ',';

                optionalCsv(out, s.parallelEfficiencyPercent);
                out << ',';

                out
                    << s.sgp4ReductionPercent << ','
                    << s.pairReductionPercent << ','
                    << s.passedRuns
                    << "\r\n";
            }

            closeFile(out);
        }

        // ====================================
        // 3. 기준 결과 비교 CSV
        // ====================================

        void writeComparisons(
            const fs::path& path,
            const PerformanceBenchmarkResult& result
        )
        {
            auto out = openFile(path);

            out
                << "mode,kind,primary_id,secondary_id,status,"
                << "baseline_time_utc,actual_time_utc,"
                << "baseline_distance_km,actual_distance_km"
                << "\r\n";

            for (std::size_t i = 0;
                 i < PerformanceModeCount;
                 ++i)
            {
                const auto mode =
                    static_cast<PerformanceMode>(i);

                const auto& comparison =
                    result.referenceComparisons[i];

                for (const auto& row : comparison.rows)
                {
                    const auto& record =
                        row.left
                            ? *row.left
                            : row.right.value();

                    out
                        << PerformanceBenchmark::modeName(mode)
                        << ','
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
            }

            closeFile(out);
        }

        // ====================================
        // 4. JSON 종합 보고서
        // ====================================

        void writeJson(
            const fs::path& path,
            const PerformanceBenchmarkResult& result
        )
        {
            auto out = openFile(path);

            const auto& c = result.config;

            out
                << "{\n"

                << "  \"satellite_count\": "
                << result.satelliteCount << ",\n"

                << "  \"start_utc\": \""
                << TimeUtils::toISO8601(result.start)
                << "\",\n"

                << "  \"end_utc\": \""
                << TimeUtils::toISO8601(result.end)
                << "\",\n"

                << "  \"workers\": "
                << c.workerCount << ",\n"

                << "  \"repetitions_per_mode\": "
                << c.repetitions << ",\n"

                << "  \"warmups_per_mode\": 1,\n"

                << "  \"step_seconds\": "
                << c.analysis.search.stepSeconds << ",\n"

                << "  \"threshold_km\": "
                << c.analysis.search.screeningThresholdKm
                << ",\n"

                << "  \"time_tolerance_seconds\": "
                << c.analysis.search.timeTolerance << ",\n"

                << "  \"refinement_method\": \""
                << (
                    c.analysis.method == RefinementMethod::Bisection
                        ? "bisection"
                        : "ternary"
                ) << "\",\n"

                << "  \"max_cache_payload_bytes\": "
                << c.maxPayloadBytes << ",\n"

                << "  \"max_samples\": "
                << c.analysis.search.maxSamples << ",\n"

                << "  \"max_satellites\": "
                << c.analysis.maxSatellites << ",\n"

                << "  \"max_load_factor\": "
                << c.maxLoadFactor << ",\n"

                << "  \"assumed_speed_bound_km_s\": ";

            optionalJson(out, c.assumedMaxSpeedKmS);

            out
                << ",\n"

                << "  \"continuous_bound_certified\": false,\n"

                << "  \"comparison_tolerance\": 0,\n"

                << "  \"total_measured_runs\": "
                << result.runs.size() << ",\n"

                << "  \"all_passed\": "
                << boolean(result.allPassed) << ",\n"

                << "  \"modes\": [\n";

            for (std::size_t i = 0;
                 i < PerformanceModeCount;
                 ++i)
            {
                const auto& s = result.statistics[i];
                const auto& t = s.timing;

                out
                    << "    {\n"

                    << "      \"mode\": \""
                    << PerformanceBenchmark::modeName(s.mode)
                    << "\",\n"

                    << "      \"workers\": "
                    << s.workers << ",\n"

                    << "      \"mean_ms\": "
                    << t.meanMs << ",\n"

                    << "      \"median_ms\": "
                    << t.medianMs << ",\n"

                    << "      \"sample_stddev_ms\": "
                    << t.sampleStdDevMs << ",\n"

                    << "      \"min_ms\": "
                    << t.minMs << ",\n"

                    << "      \"max_ms\": "
                    << t.maxMs << ",\n"

                    << "      \"mean_cache_build_ms\": "
                    << s.meanCacheBuildMs << ",\n"

                    << "      \"mean_screening_ms\": "
                    << s.meanScreeningMs << ",\n"

                    << "      \"speedup_vs_sequential\": ";

                optionalJson(out, s.speedupVsSequential);

                out
                    << ",\n"
                    << "      \"time_reduction_percent\": ";

                optionalJson(out, s.timeReductionPercent);

                out
                    << ",\n"
                    << "      \"speedup_vs_cached\": ";

                optionalJson(out, s.speedupVsCached);

                out
                    << ",\n"
                    << "      \"parallel_efficiency_percent\": ";

                optionalJson(
                    out,
                    s.parallelEfficiencyPercent
                );

                out
                    << ",\n"

                    << "      \"sgp4_reduction_percent\": "
                    << s.sgp4ReductionPercent << ",\n"

                    << "      \"pair_reduction_percent\": "
                    << s.pairReductionPercent << ",\n"

                    << "      \"passed_runs\": "
                    << s.passedRuns << "\n"

                    << "    }";

                if (i + 1 != PerformanceModeCount)
                {
                    out << ',';
                }

                out << '\n';
            }

            out
                << "  ]\n"
                << "}\n";

            closeFile(out);
        }
    }

    // ====================================
    // 5. 전체 성능 보고서 생성
    // ====================================

    void PerformanceReportExporter::writeReports(
        const std::filesystem::path& directory,
        const PerformanceBenchmarkResult& result
    )
    {
        std::filesystem::create_directories(directory);

        writeRuns(
            directory / "performance_runs.csv",
            result
        );

        writeStatistics(
            directory / "performance_statistics.csv",
            result
        );

        writeComparisons(
            directory / "performance_comparisons.csv",
            result
        );

        writeJson(
            directory / "performance_summary.json",
            result
        );
    }
}