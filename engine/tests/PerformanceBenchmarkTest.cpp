#include "optimization/PerformanceBenchmark.hpp"
#include "optimization/PerformanceReportExporter.hpp"

#include "satellite/OMMParser.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orbit;

namespace
{
    namespace fs = std::filesystem;

    template<class E, class F>
    bool rejects(F&& function)
    {
        try
        {
            function();
        }
        catch (const E&)
        {
            return true;
        }

        return false;
    }

    struct TemporaryDirectory
    {
        fs::path path;

        TemporaryDirectory()
        {
            const auto stamp =
                std::chrono::steady_clock::now()
                    .time_since_epoch().count();

            path = fs::temp_directory_path() /
                (
                    "orbit_performance_test_" +
                    std::to_string(stamp)
                );

            if (!fs::create_directory(path))
            {
                throw std::runtime_error(
                    "Cannot create test directory"
                );
            }
        }

        ~TemporaryDirectory()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    };
}

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    const auto check =
        [&](const char* name, bool ok)
        {
            ++total;

            if (ok)
            {
                ++passed;
            }

            std::cout
                << "[" << name << "] "
                << (ok ? "PASS" : "FAIL")
                << "\n";
        };

    try
    {
        // 1. 평균 및 표준편차 계산 검증.
        const auto timing =
            ConjunctionBenchmark::summarize(
                {1.0, 2.0, 3.0}
            );

        check(
            "TIMING STATISTICS",
            timing.meanMs == 2.0 &&
            timing.medianMs == 2.0 &&
            timing.sampleStdDevMs == 1.0 &&
            timing.minMs == 1.0 &&
            timing.maxMs == 3.0
        );

        // 2. 실행 순서의 중복 및 위치 균형 검증.
        bool orderValid = true;

        std::array<
            std::array<int, PerformanceModeCount>,
            PerformanceModeCount
        > positions{};

        for (std::size_t r = 0; r < 12; ++r)
        {
            const auto order =
                PerformanceBenchmark::executionOrder(r);

            const std::set<PerformanceMode> unique(
                order.begin(), order.end()
            );

            if (unique.size() != PerformanceModeCount)
            {
                orderValid = false;
            }

            for (std::size_t i = 0;
                 i < PerformanceModeCount;
                 ++i)
            {
                const auto mode =
                    static_cast<std::size_t>(order[i]);

                if (mode >= PerformanceModeCount)
                {
                    orderValid = false;
                    continue;
                }

                ++positions[mode][i];
            }
        }

        for (const auto& row : positions)
        {
            for (int count : row)
            {
                if (count != 2)
                {
                    orderValid = false;
                }
            }
        }

        check("BALANCED EXECUTION ORDER", orderValid);

        // Step 29와 동일한 합성 궤도 구성.
        auto first =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            ).at(0);

        auto second = first;
        second.noradId = first.noradId + 1;
        second.name = "SYNTHETIC NEAR ORBIT";

        second.meanAnomaly =
            std::fmod(first.meanAnomaly + 1.0, 360.0);

        auto third = first;
        third.noradId = first.noradId + 2;
        third.name = "SYNTHETIC FAR ORBIT";

        third.meanAnomaly =
            std::fmod(first.meanAnomaly + 180.0, 360.0);

        const std::vector<OMM> satellites{
            first, second, third
        };

        const auto start =
            TimeUtils::parseISO8601(first.epoch);

        const auto end =
            start + std::chrono::seconds(600);

        PerformanceBenchmarkConfig config;

        config.workerCount = 2;
        config.repetitions = 2;

        config.analysis.method =
            RefinementMethod::Bisection;

        config.analysis.search.stepSeconds = 30.0;
        config.analysis.search.timeTolerance = 0.1;
        config.analysis.search.screeningThresholdKm = 100.0;

        config.assumedMaxSpeedKmS = 12.0;

        const PerformanceBenchmark benchmark(config);

        const auto result = benchmark.run(
            satellites, start, end
        );

        // 3. 실행 횟수.
        check(
            "RUN COUNT",
            result.runs.size() == 12
        );

        // 4. 전체 검증 통과.
        check(
            "ALL MODES AGREEMENT",
            result.allPassed &&
            std::all_of(
                result.runs.begin(),
                result.runs.end(),
                [](const PerformanceRunResult& r)
                {
                    return r.passed();
                }
            )
        );

        // 5. 각 모드의 반복 횟수.
        bool repeatCountValid = true;

        for (const auto& s : result.statistics)
        {
            if (s.passedRuns != config.repetitions)
            {
                repeatCountValid = false;
            }
        }

        check("REPETITION ACCOUNTING", repeatCountValid);

        // 6. 기본 위성 쌍 개수 검증.
        bool pairAccounting = true;

        for (const auto& r : result.runs)
        {
            if (r.totalPairs != 3 ||
                r.analyzedPairs + r.prunedPairs != 3)
            {
                pairAccounting = false;
            }
        }

        check("PAIR ACCOUNTING", pairAccounting);

        // 7. 기존 캐시 호출량과 작업량 검증.
        bool cacheAccounting = true;

        for (const auto& r : result.runs)
        {
            if (r.mode == PerformanceMode::Sequential)
            {
                if (r.cacheSGP4Calls != 0 ||
                    r.cachePayloadBytes != 0)
                {
                    cacheAccounting = false;
                }
            }
            else
            {
                if (r.cacheSGP4Calls != 63 ||
                    r.cachePayloadBytes == 0)
                {
                    cacheAccounting = false;
                }
            }
        }

        check("CACHE ACCOUNTING", cacheAccounting);

        // 8. 후보 감소 및 기존 이벤트 보존.
        bool pruningValid = true;

        for (const auto& r : result.runs)
        {
            if (
                r.mode ==
                    PerformanceMode::SpatialTemporalBrute ||
                r.mode ==
                    PerformanceMode::SpatialTemporalHash
            )
            {
                if (r.analyzedPairs != 1 ||
                    r.prunedPairs != 2 ||
                    r.expectedMissingSummaries != 2 ||
                    r.coarseEvaluations != 21 ||
                    r.missingUnresolved != 0 ||
                    r.unexpectedDifferences != 0)
                {
                    pruningValid = false;
                }
            }
        }

        check("SCREENING ACCOUNTING", pruningValid);

        // 9. 성능 지표 계산 검증.
        bool speedupValid = true;

        for (const auto& s : result.statistics)
        {
            if (s.timing.meanMs > 0.0)
            {
                const double expected =
                    result.statistics[0].timing.meanMs /
                    s.timing.meanMs;

                if (!s.speedupVsSequential ||
                    std::abs(
                        *s.speedupVsSequential - expected
                    ) > 1.0e-12)
                {
                    speedupValid = false;
                }
            }
        }

        check("SPEEDUP ACCOUNTING", speedupValid);

        // 10. 속도 상한 미지정 시 전체 분석.
        auto fallbackConfig = config;

        fallbackConfig.assumedMaxSpeedKmS.reset();

        const auto fallback =
            PerformanceBenchmark(fallbackConfig)
                .run(satellites, start, end);

        bool fallbackValid = fallback.allPassed;

        for (const auto& r : fallback.runs)
        {
            if (r.analyzedPairs != 3 ||
                r.prunedPairs != 0)
            {
                fallbackValid = false;
            }
        }

        check("FULL COVERAGE FALLBACK", fallbackValid);

        // 11. 보고서 파일 생성 검증.
        const TemporaryDirectory directory;

        PerformanceReportExporter::writeReports(
            directory.path,
            result
        );

        bool filesValid = true;

        for (const auto* name : {
            "performance_runs.csv",
            "performance_statistics.csv",
            "performance_comparisons.csv",
            "performance_summary.json"
        })
        {
            const auto path = directory.path / name;

            if (!fs::is_regular_file(path) ||
                fs::file_size(path) == 0)
            {
                filesValid = false;
            }
        }

        check("REPORT EXPORT", filesValid);

        // 12. 잘못된 반복 횟수 검증.
        check(
            "INVALID REPETITION COUNT",
            rejects<std::invalid_argument>(
                [&]
                {
                    auto invalid = config;
                    invalid.repetitions = 0;

                    const PerformanceBenchmark b(invalid);
                }
            )
        );

        // 13. 잘못된 Worker 수 검증.
        check(
            "INVALID WORKER COUNT",
            rejects<std::invalid_argument>(
                [&]
                {
                    auto invalid = config;
                    invalid.workerCount = 0;

                    const PerformanceBenchmark b(invalid);
                }
            )
        );

        // 14. 잘못된 시간 구간 검증.
        check(
            "INVALID INTERVAL",
            rejects<std::invalid_argument>(
                [&]
                {
                    benchmark.run(
                        satellites, end, start
                    );
                }
            )
        );

        std::cout
            << "\n====================================\n"
            << "       PERFORMANCE BENCHMARK TEST\n"
            << "====================================\n"

            << "Passed: "
            << passed << " / " << total << "\n";

        return passed == total ? 0 : 1;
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