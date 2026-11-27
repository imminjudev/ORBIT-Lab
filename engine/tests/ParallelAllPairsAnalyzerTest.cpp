#include <iostream>
#include <vector>
#include <chrono>
#include <cmath>
#include <stdexcept>

#include "satellite/OMMParser.hpp"

#include "conjunction/ConjunctionBenchmark.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

#include "optimization/ParallelAllPairsAnalyzer.hpp"

using namespace orbit;

namespace
{
    // Cached Sequential과 Parallel 결과 비교
    bool agrees(
        const CachedAllPairsResult& baseline,
        const ParallelAllPairsResult& parallel
    )
    {
        const ConjunctionRiskClassifier classifier;

        BenchmarkCase left{
            baseline.catalog,
            classifier.generate(baseline.catalog)
        };

        BenchmarkCase right{
            parallel.analysis.catalog,
            classifier.generate(parallel.analysis.catalog)
        };

        const auto comparison =
            ConjunctionBenchmark::compare(
                left,
                right,
                {0.0, 0.0, 0.0}
            );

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

            baseline.getActualSGP4Calls() ==
                parallel.analysis.getActualSGP4Calls() &&

            ParallelAllPairsAnalyzer::validateAccounting(
                parallel
            );
    }

    ParallelAllPairsResult runParallel(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const AllPairsConfig& analysis,
        std::size_t workers
    )
    {
        ParallelAllPairsConfig config;

        config.analysis = analysis;
        config.workerCount = workers;

        config.concurrency =
            SGP4Concurrency::Guarded;

        const ParallelAllPairsAnalyzer analyzer(config);

        return analyzer.analyze(
            satellites,
            start,
            end
        );
    }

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
}

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    auto check =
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
        // --------------------------------
        // 1. 테스트 위성 준비
        // --------------------------------

        auto first =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            ).at(0);

        auto second = first;
        auto third = first;

        second.noradId = first.noradId + 1;
        second.name = "SYNTHETIC OFFSET A";

        second.meanAnomaly = std::fmod(
            first.meanAnomaly + 1.0,
            360.0
        );

        third.noradId = first.noradId + 2;
        third.name = "SYNTHETIC OFFSET B";

        third.meanAnomaly = std::fmod(
            first.meanAnomaly + 2.0,
            360.0
        );

        const std::vector<OMM> satellites{
            first,
            second,
            third
        };

        const auto start =
            TimeUtils::parseISO8601(first.epoch);

        const auto end =
            start + std::chrono::seconds(600);

        AllPairsConfig config;

        config.method =
            RefinementMethod::Bisection;

        config.search.stepSeconds = 30.0;

        config.search.timeTolerance = 0.1;

        config.search.screeningThresholdKm =
            20000.0;

        // --------------------------------
        // 2. 기존 순차 캐싱 기준 결과
        // --------------------------------

        const CachedAllPairsAnalyzer baselineAnalyzer(
            config
        );

        const auto baseline =
            baselineAnalyzer.analyze(
                satellites,
                start,
                end
            );

        const auto p1 =
            runParallel(
                satellites, start, end, config, 1
            );

        const auto p2 =
            runParallel(
                satellites, start, end, config, 2
            );

        const auto p4 =
            runParallel(
                satellites, start, end, config, 4
            );

        const auto p8 =
            runParallel(
                satellites, start, end, config, 8
            );

        // --------------------------------
        // 3. 카탈로그 분석 개수
        // --------------------------------

        check(
            "CATALOG DIMENSIONS",
            p4.analysis.catalog.statistics
                .totalSatellites == 3 &&
            p4.parallel.pairTasks == 3 &&
            p4.analysis.catalog.statistics
                .analyzedPairs == 3
        );

        // --------------------------------
        // 4. Worker 개수별 정확성
        // --------------------------------

        check(
            "ONE WORKER AGREEMENT",
            agrees(baseline, p1)
        );

        check(
            "TWO WORKER AGREEMENT",
            agrees(baseline, p2)
        );

        check(
            "FOUR WORKER AGREEMENT",
            agrees(baseline, p4)
        );

        check(
            "EIGHT WORKER AGREEMENT",
            agrees(baseline, p8)
        );

        // --------------------------------
        // 5. 캐시 및 호출량 일치
        // --------------------------------

        check(
            "SGP4 CALL COUNT PRESERVED",
            p4.analysis.cacheStatistics
                .stateCount == 63 &&
            p4.analysis.cacheStatistics
                .sgp4Evaluations == 63 &&
            p4.analysis.getActualSGP4Calls() ==
                baseline.getActualSGP4Calls()
        );

        // --------------------------------
        // 6. 위성 쌍 결과 순서
        // --------------------------------

        bool sameOrder =
            p4.analysis.catalog.pairs.size() ==
            baseline.catalog.pairs.size();

        if (sameOrder)
        {
            for (std::size_t i = 0;
                 i < baseline.catalog.pairs.size();
                 ++i)
            {
                const auto& a =
                    baseline.catalog.pairs[i];

                const auto& b =
                    p4.analysis.catalog.pairs[i];

                if (
                    a.primaryNoradId != b.primaryNoradId ||
                    a.secondaryNoradId != b.secondaryNoradId
                )
                {
                    sameOrder = false;
                    break;
                }
            }
        }

        check(
            "DETERMINISTIC PAIR ORDER",
            sameOrder
        );

        // --------------------------------
        // 7. 반복 실행 재현성
        // --------------------------------

        bool reproducible = true;

        for (int r = 0; r < 5; ++r)
        {
            const auto repeated =
                runParallel(
                    satellites,
                    start,
                    end,
                    config,
                    4
                );

            if (!agrees(baseline, repeated))
            {
                reproducible = false;
            }
        }

        check(
            "REPEATED PARALLEL AGREEMENT",
            reproducible
        );

        // --------------------------------
        // 8. 삼분 탐색 호환성
        // --------------------------------

        auto ternaryConfig = config;

        ternaryConfig.method =
            RefinementMethod::TernarySearch;

        const auto ternaryBaseline =
            CachedAllPairsAnalyzer(
                ternaryConfig
            ).analyze(
                satellites,
                start,
                end
            );

        const auto ternary =
            runParallel(
                satellites,
                start,
                end,
                ternaryConfig,
                4
            );

        check(
            "TERNARY SEARCH AGREEMENT",
            agrees(ternaryBaseline, ternary)
        );

        // --------------------------------
        // 9. 마지막 시간 구간 검증
        // --------------------------------

        const auto partialEnd =
            start + std::chrono::seconds(65);

        const auto partialBaseline =
            baselineAnalyzer.analyze(
                satellites,
                start,
                partialEnd
            );

        const auto partial =
            runParallel(
                satellites,
                start,
                partialEnd,
                config,
                4
            );

        check(
            "PARTIAL FINAL STEP",
            partial.analysis.cacheStatistics
                .sampleCount == 4 &&
            agrees(partialBaseline, partial)
        );

        // --------------------------------
        // 10. 동일 궤도 미해결 후보 보존
        // --------------------------------

        auto identical = first;

        identical.noradId = first.noradId + 10;
        identical.name = "SYNTHETIC IDENTICAL ORBIT";

        const std::vector<OMM> identicalCatalog{
            first,
            identical
        };

        const auto plateauBaseline =
            baselineAnalyzer.analyze(
                identicalCatalog,
                start,
                end
            );

        const auto plateau =
            runParallel(
                identicalCatalog,
                start,
                end,
                config,
                4
            );

        check(
            "PLATEAU PRESERVATION",
            plateau.analysis.catalog.encounters.empty() &&
            plateau.analysis.catalog.unresolved.size() == 1 &&
            agrees(plateauBaseline, plateau)
        );

        // --------------------------------
        // 11. 캐시 메모리 제한
        // --------------------------------

        check(
            "CACHE MEMORY LIMIT",
            rejects<std::length_error>(
                [&]
                {
                    ParallelAllPairsConfig limited;

                    limited.analysis = config;
                    limited.workerCount = 2;
                    limited.maxPayloadBytes = 1;

                    ParallelAllPairsAnalyzer(
                        limited
                    ).analyze(
                        satellites,
                        start,
                        end
                    );
                }
            )
        );

        // --------------------------------
        // 12. 잘못된 Worker 개수
        // --------------------------------

        check(
            "INVALID WORKER COUNT",
            rejects<std::invalid_argument>(
                [&]
                {
                    ParallelAllPairsConfig invalid;

                    invalid.analysis = config;
                    invalid.workerCount = 0;

                    const ParallelAllPairsAnalyzer
                        analyzer(invalid);
                }
            )
        );

        // --------------------------------
        // 13. 잘못된 분석 시간
        // --------------------------------

        check(
            "INVALID INTERVAL",
            rejects<std::invalid_argument>(
                [&]
                {
                    runParallel(
                        satellites,
                        end,
                        start,
                        config,
                        4
                    );
                }
            )
        );

        // --------------------------------
        // 14. 중복 NORAD ID
        // --------------------------------

        check(
            "DUPLICATE NORAD ID",
            rejects<std::invalid_argument>(
                [&]
                {
                    runParallel(
                        {first, first},
                        start,
                        end,
                        config,
                        4
                    );
                }
            )
        );

        // --------------------------------
        // 15. 기준 거리 밖의 후보
        // --------------------------------

        auto outsideConfig = config;

        outsideConfig.search.screeningThresholdKm =
            0.001;

        const auto outsideBaseline =
            CachedAllPairsAnalyzer(
                outsideConfig
            ).analyze(
                satellites,
                start,
                end
            );

        const auto outside =
            runParallel(
                satellites,
                start,
                end,
                outsideConfig,
                4
            );

        check(
            "OUTSIDE THRESHOLD AGREEMENT",
            outside.analysis.catalog.encounters.empty() &&
            outside.analysis.catalog.statistics
                .outsideThreshold > 0 &&
            agrees(outsideBaseline, outside)
        );

        // --------------------------------
        // 16. 최종 통계
        // --------------------------------

        const auto& stats =
            p4.parallel.pool;

        std::cout
            << "\n[PARALLEL STATISTICS]\n"

            << "Pair Tasks: "
            << p4.parallel.pairTasks << "\n"

            << "Workers: "
            << stats.workerCount << "\n"

            << "Submitted: "
            << stats.submitted << "\n"

            << "Completed: "
            << stats.completed << "\n"

            << "Peak Active: "
            << stats.peakActive << "\n"

            << "Actual SGP4 Calls: "
            << p4.analysis.getActualSGP4Calls()
            << "\n"

            << "Baseline SGP4 Calls: "
            << baseline.getActualSGP4Calls()
            << "\n";

        std::cout
            << "\n====================================\n"
            << "      PARALLEL ALL-PAIRS TEST\n"
            << "====================================\n"

            << "Passed: "
            << passed << " / " << total
            << "\n";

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