#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "satellite/OMMParser.hpp"

#include "conjunction/ConjunctionBenchmark.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

#include "optimization/CachedAllPairsAnalyzer.hpp"

using namespace orbit;

namespace
{
    struct TestResult
    {
        BenchmarkCase baseline;
        BenchmarkCase cached;

        CacheStatistics cacheStatistics;

        std::uint64_t actualCalls{0};
        std::uint64_t eliminatedCalls{0};

        bool accountingValid{false};
    };

    // 기존 순차 분석과 캐싱 분석을 각각 실행
    TestResult runCase(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const AllPairsConfig& config
    )
    {
        TestResult result;

        const AllPairsAnalyzer baselineAnalyzer(
            config
        );

        const CachedAllPairsAnalyzer cachedAnalyzer(
            config
        );

        const ConjunctionRiskClassifier classifier;

        result.baseline.catalog =
            baselineAnalyzer.analyze(
                satellites,
                start,
                end
            );

        result.baseline.report =
            classifier.generate(
                result.baseline.catalog
            );

        auto optimized =
            cachedAnalyzer.analyze(
                satellites,
                start,
                end
            );

        result.cacheStatistics =
            optimized.cacheStatistics;

        result.actualCalls =
            optimized.getActualSGP4Calls();

        result.eliminatedCalls =
            optimized.getEliminatedSGP4Calls();

        result.accountingValid =
            CachedAllPairsAnalyzer::validateAccounting(
                optimized
            );

        result.cached.catalog =
            std::move(optimized.catalog);

        result.cached.report =
            classifier.generate(
                result.cached.catalog
            );

        return result;
    }

    ComparisonResult compareCore(
        const TestResult& result
    )
    {
        // 모든 비교 허용 오차를 0으로 설정
        return ConjunctionBenchmark::compare(
            result.baseline,
            result.cached,
            {0.0, 0.0, 0.0}
        );
    }

    bool compareDetails(
        const TestResult& result
    )
    {
        return CachedAllPairsAnalyzer::sameEncounterDetails(
            result.baseline.catalog,
            result.cached.catalog
        );
    }

    bool compareWork(
        const TestResult& result
    )
    {
        return CachedAllPairsAnalyzer::sameWorkCounts(
            result.baseline.catalog.statistics,
            result.cached.catalog.statistics
        );
    }

    // 예외 처리 테스트용 함수
    template<typename ExceptionType, typename Function>
    bool rejects(Function function)
    {
        try
        {
            function();
        }
        catch (const ExceptionType&)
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

    const auto check =
        [&](const std::string& name, bool success)
        {
            ++total;

            if (success)
            {
                ++passed;
            }

            std::cout
                << "[" << name << "] "
                << (success ? "PASS" : "FAIL")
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

        second.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 1.0,
                360.0
            );

        third.noradId = first.noradId + 2;
        third.name = "SYNTHETIC OFFSET B";

        third.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 2.0,
                360.0
            );

        const std::vector<OMM> satellites{
            first,
            second,
            third
        };

        const auto start =
            TimeUtils::parseISO8601(
                first.epoch
            );

        const auto end =
            start + std::chrono::seconds(600);

        AllPairsConfig config;

        config.method =
            RefinementMethod::Bisection;

        config.search.stepSeconds = 30.0;
        config.search.timeTolerance = 0.1;

        // 정밀 탐색 및 구간 분석을 실제로
        // 검증하기 위한 테스트용 넓은 기준 거리
        config.search.screeningThresholdKm =
            20000.0;

        const auto result =
            runCase(
                satellites,
                start,
                end,
                config
            );

        const auto& stats =
            result.cached.catalog.statistics;

        const auto comparison =
            compareCore(result);

        // --------------------------------
        // 2. 카탈로그 크기
        // --------------------------------

        check(
            "CATALOG DIMENSIONS",
            stats.totalSatellites == 3 &&
            stats.totalPairs == 3 &&
            stats.analyzedPairs == 3 &&
            result.cached.catalog.pairs.size() == 3
        );

        // --------------------------------
        // 3. 캐시 상태 개수
        // --------------------------------

        check(
            "CACHE STATE COUNT",
            result.cacheStatistics.sampleCount == 21 &&
            result.cacheStatistics.stateCount == 63 &&
            result.cacheStatistics.sgp4Evaluations == 63
        );

        // --------------------------------
        // 4. 기본 샘플링 횟수
        // --------------------------------

        check(
            "COARSE PAIR EVALUATIONS",
            stats.coarseEvaluations == 63 &&
            compareWork(result)
        );

        // --------------------------------
        // 5. 중복 SGP4 호출 제거
        // --------------------------------

        check(
            "SGP4 CALL REDUCTION",
            result.eliminatedCalls == 63 &&
            result.actualCalls + 63 ==
                result.baseline.catalog.statistics
                    .getTotalSGP4Evaluations()
        );

        // --------------------------------
        // 6. 핵심 결과 일치
        // --------------------------------

        check(
            "EXACT CORE RESULT AGREEMENT",
            comparison.agrees() &&
            comparison.matched > 0
        );

        // --------------------------------
        // 7. 상세 기하학 결과 일치
        // --------------------------------

        check(
            "EXACT ENCOUNTER DETAILS",
            !result.cached.catalog.encounters.empty() &&
            compareDetails(result)
        );

        // --------------------------------
        // 8. 실제 SGP4 호출 검증
        // --------------------------------

        check(
            "ACTUAL SGP4 ACCOUNTING",
            result.accountingValid
        );

        // --------------------------------
        // 9. 이분법 근접 접근 결과
        // --------------------------------

        check(
            "BISECTION ENCOUNTER ANALYSIS",
            !result.cached.catalog.encounters.empty() &&
            !result.cached.report.entries.empty()
        );

        // --------------------------------
        // 10. 삼분 탐색 호환성
        // --------------------------------

        auto ternaryConfig = config;

        ternaryConfig.method =
            RefinementMethod::TernarySearch;

        const auto ternary =
            runCase(
                satellites,
                start,
                end,
                ternaryConfig
            );

        check(
            "TERNARY SEARCH AGREEMENT",
            compareCore(ternary).agrees() &&
            compareWork(ternary) &&
            compareDetails(ternary) &&
            ternary.accountingValid
        );

        // --------------------------------
        // 11. 마지막 시간 간격이 짧은 경우
        // --------------------------------

        const auto partial =
            runCase(
                satellites,
                start,
                start + std::chrono::seconds(65),
                config
            );

        check(
            "PARTIAL FINAL STEP AGREEMENT",
            partial.cacheStatistics.sampleCount == 4 &&
            partial.cached.catalog.statistics
                .coarseEvaluations == 12 &&
            compareCore(partial).agrees() &&
            compareDetails(partial) &&
            compareWork(partial) &&
            partial.accountingValid
        );

        // --------------------------------
        // 12. 동일 궤도 Plateau 검증
        // --------------------------------

        auto identical = first;

        identical.noradId = first.noradId + 10;
        identical.name = "SYNTHETIC IDENTICAL ORBIT";

        const auto plateau =
            runCase(
                {first, identical},
                start,
                end,
                config
            );

        check(
            "PLATEAU PRESERVATION",
            plateau.cached.catalog.encounters.empty() &&
            plateau.cached.catalog.unresolved.size() == 1 &&
            plateau.cached.catalog.statistics
                .sampledPlateaus == 1 &&
            compareCore(plateau).agrees() &&
            compareWork(plateau) &&
            plateau.accountingValid
        );

        // --------------------------------
        // 13. 기준 거리 밖의 후보 검증
        // --------------------------------

        auto outsideConfig = config;

        outsideConfig.search.screeningThresholdKm =
            0.001;

        const auto outside =
            runCase(
                satellites,
                start,
                end,
                outsideConfig
            );

        check(
            "OUTSIDE THRESHOLD AGREEMENT",
            outside.cached.catalog.encounters.empty() &&
            outside.cached.catalog.statistics
                .outsideThreshold > 0 &&
            compareCore(outside).agrees() &&
            compareWork(outside) &&
            outside.accountingValid
        );

        // --------------------------------
        // 14. 메모리 제한 검증
        // --------------------------------

        check(
            "CACHE MEMORY LIMIT",
            rejects<std::length_error>([&]()
            {
                const CachedAllPairsAnalyzer limited(
                    config,
                    1
                );

                limited.analyze(
                    satellites,
                    start,
                    end
                );
            })
        );

        // --------------------------------
        // 15. 잘못된 시간 범위
        // --------------------------------

        check(
            "INVALID INTERVAL",
            rejects<std::invalid_argument>([&]()
            {
                const CachedAllPairsAnalyzer analyzer(
                    config
                );

                analyzer.analyze(
                    satellites,
                    end,
                    start
                );
            })
        );

        // --------------------------------
        // 16. 지원하지 않는 정밀 탐색 방법
        // --------------------------------

        check(
            "INVALID REFINEMENT METHOD",
            rejects<std::invalid_argument>([&]()
            {
                auto invalid = config;

                invalid.method =
                    RefinementMethod::SampledPlateau;

                const CachedAllPairsAnalyzer analyzer(
                    invalid
                );
            })
        );

        // --------------------------------
        // 17. 소수 초 시간 간격 거부
        // --------------------------------

        check(
            "FRACTIONAL STEP REJECTED",
            rejects<std::invalid_argument>([&]()
            {
                auto invalid = config;

                invalid.search.stepSeconds = 0.5;

                const CachedAllPairsAnalyzer analyzer(
                    invalid
                );
            })
        );

        // --------------------------------
        // 18. 중복 NORAD ID 거부
        // --------------------------------

        check(
            "DUPLICATE NORAD ID",
            rejects<std::invalid_argument>([&]()
            {
                const CachedAllPairsAnalyzer analyzer(
                    config
                );

                analyzer.analyze(
                    {first, first},
                    start,
                    end
                );
            })
        );

        // --------------------------------
        // 19. 최종 결과
        // --------------------------------

        std::cout
            << "\n[INTEGRATION STATISTICS]\n"
            << "Satellites: "
            << stats.totalSatellites << "\n"

            << "Pairs: "
            << stats.totalPairs << "\n"

            << "Coarse Pair Evaluations: "
            << stats.coarseEvaluations << "\n"

            << "Cached States: "
            << result.cacheStatistics.stateCount << "\n"

            << "Baseline SGP4 Calls: "
            << result.baseline.catalog.statistics
                   .getTotalSGP4Evaluations()
            << "\n"

            << "Actual Cached SGP4 Calls: "
            << result.actualCalls << "\n"

            << "Eliminated SGP4 Calls: "
            << result.eliminatedCalls << "\n"

            << "Matched Core Records: "
            << comparison.matched << "\n"

            << "Different Core Records: "
            << comparison.different << "\n";

        std::cout
            << "\n====================================\n"
            << "       CACHED ALL-PAIRS TEST\n"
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