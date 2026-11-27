#include <iostream>
#include <cmath>
#include <chrono>
#include <string>
#include <vector>
#include <set>
#include <utility>
#include <algorithm>
#include <stdexcept>
#include <exception>

#include "satellite/OMMParser.hpp"
#include "conjunction/AllPairsAnalyzer.hpp"

using namespace orbit;

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    auto check =
        [&](const std::string& name, bool success)
    {
        ++total;

        if (success)
        {
            ++passed;
        }

        std::cout << "[" << name << "] "
                  << (success ? "PASS" : "FAIL")
                  << "\n";
    };

    try
    {
        // 1. 위성 쌍 개수 검증
        check(
            "PAIR COUNT",
            AllPairsAnalyzer::calculatePairCount(0) == 0 &&
            AllPairsAnalyzer::calculatePairCount(1) == 0 &&
            AllPairsAnalyzer::calculatePairCount(2) == 1 &&
            AllPairsAnalyzer::calculatePairCount(3) == 3 &&
            AllPairsAnalyzer::calculatePairCount(18) == 153 &&
            AllPairsAnalyzer::calculatePairCount(100) == 4950 &&
            AllPairsAnalyzer::calculatePairCount(1000) == 499500
        );

        // 2. 테스트용 궤도 데이터 준비
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        auto first = records.at(0);
        auto second = first;
        auto third = first;

        second.noradId = first.noradId + 1;
        second.name = "SYNTHETIC COPY";

        third.noradId = first.noradId + 2;
        third.name = "SYNTHETIC OFFSET";

        // 궤도상의 위상을 변경한 가상 객체
        third.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 1.0,
                360.0
            );

        const std::vector<OMM> satellites{
            first,
            second,
            third
        };

        SGP4Propagator propagator;

        propagator.initialize(first);

        const auto start =
            propagator.getEpoch();

        const auto end =
            start + std::chrono::seconds(600);

        AllPairsConfig config;

        config.search.stepSeconds = 30.0;

        // 일반 근접 후보 분석 경로를 검증하기 위해
        // 의도적으로 큰 기준 거리 사용
        config.search.screeningThresholdKm = 20000.0;

        config.search.timeTolerance = 0.1;

        config.method =
            RefinementMethod::TernarySearch;

        AllPairsAnalyzer analyzer(config);

        const auto result =
            analyzer.analyze(
                satellites,
                start,
                end
            );

        const auto& stats = result.statistics;

        // 3. 모든 위성 쌍 처리 여부
        check(
            "ALL PAIRS PROCESSED",
            stats.totalSatellites == 3 &&
            stats.totalPairs == 3 &&
            stats.analyzedPairs == 3 &&
            result.pairs.size() == 3
        );

        // 4. 위성 쌍 중복 검사
        std::set<std::pair<int, int>> actualPairs;

        bool validPairs = true;

        for (const auto& pair : result.pairs)
        {
            if (pair.primaryNoradId ==
                pair.secondaryNoradId)
            {
                validPairs = false;
            }

            const auto ids = std::minmax(
                pair.primaryNoradId,
                pair.secondaryNoradId
            );

            if (!actualPairs.emplace(
                    ids.first, ids.second
                ).second)
            {
                validPairs = false;
            }
        }

        check(
            "UNIQUE SATELLITE PAIRS",
            validPairs &&
            actualPairs.size() == 3 &&
            actualPairs.contains({
                first.noradId, second.noradId
            }) &&
            actualPairs.contains({
                first.noradId, third.noradId
            }) &&
            actualPairs.contains({
                second.noradId, third.noradId
            })
        );

        // 5. 기본 샘플 계산 횟수
        // 600초 / 30초 + 1 = 21 samples
        check(
            "COARSE EVALUATION COUNT",
            stats.coarseEvaluations == 63 &&
            std::all_of(
                result.pairs.begin(),
                result.pairs.end(),

                [](const PairConjunctionSummary& pair)
                {
                    return pair.samples == 21;
                }
            )
        );

        // 6. 동일 궤도 객체의 평탄 구간 처리
        bool foundPlateau = false;

        for (const auto& unresolved :
             result.unresolved)
        {
            if (unresolved.event.primaryNoradId ==
                    first.noradId &&
                unresolved.event.secondaryNoradId ==
                    second.noradId &&
                unresolved.method ==
                    RefinementMethod::SampledPlateau &&
                unresolved.evaluations == 0 &&
                unresolved.event.getMissDistance()
                    .value_or(-1.0) <= 1e-9)
            {
                foundPlateau = true;
            }
        }

        check(
            "SAMPLED PLATEAU PRESERVED",
            foundPlateau &&
            stats.sampledPlateaus >= 1 &&
            stats.pairsWithUnresolved >= 1
        );

        // 7. 정밀 근접 접근 결과 수집
        bool validEncounters =
            !result.encounters.empty();

        for (const auto& encounter :
             result.encounters)
        {
            const auto& event = encounter.event;

            if (!event.refined ||
                !event.isWithinThreshold() ||
                !event.getTCA() ||
                !encounter.interval)
            {
                validEncounters = false;
                continue;
            }

            const auto tca = event.getTCA().value();

            if (event.primaryNoradId == first.noradId &&
                event.secondaryNoradId == second.noradId)
            {
                validEncounters = false;
            }

            if (tca < start ||
                tca > end ||
                encounter.interval->entryTime > tca ||
                encounter.interval->exitTime < tca ||
                encounter.interval->entryTime < start ||
                encounter.interval->exitTime > end)
            {
                validEncounters = false;
            }

            if (std::abs(
                    encounter.geometry.relativePositionRTN
                        .magnitude() -
                    encounter.geometry.motion.distance
                ) > 1e-7)
            {
                validEncounters = false;
            }
        }

        check(
            "ENCOUNTER COLLECTION",
            validEncounters &&
            stats.pairsWithEncounters == 2
        );

        // 8. 최근접 거리 정렬
        const bool sorted =
            std::is_sorted(
                result.encounters.begin(),
                result.encounters.end(),

                [](const ConjunctionCharacteristics& a,
                   const ConjunctionCharacteristics& b)
                {
                    return a.event.getMissDistance().value() <
                           b.event.getMissDistance().value();
                }
            );

        check(
            "DISTANCE SORTING",
            sorted
        );

        // 9. 전체 연산 통계 검증
        check(
            "STATISTICS CONSISTENCY",
            stats.localMinimumCandidates ==
                stats.outsideThreshold +
                stats.analyzedEncounters +
                stats.unresolvedCandidates &&
            stats.geometryEvaluations ==
                stats.analyzedEncounters &&
            stats.analyzedEncounters ==
                result.encounters.size() &&
            stats.unresolvedCandidates ==
                result.unresolved.size() &&
            stats.getTotalSGP4Evaluations() ==
                2 * (
                    stats.coarseEvaluations +
                    stats.refinementEvaluations +
                    stats.geometryEvaluations +
                    stats.boundaryEvaluations
                )
        );

        // 10. 동일 위성 쌍 단독 실행과 비교
        const auto isolated =
            analyzer.analyze(
                {first, third},
                start,
                end
            );

        std::vector<double> catalogDistances;
        std::vector<double> isolatedDistances;

        for (const auto& encounter :
             result.encounters)
        {
            if (encounter.event.primaryNoradId ==
                    first.noradId &&
                encounter.event.secondaryNoradId ==
                    third.noradId)
            {
                catalogDistances.push_back(
                    encounter.event.getMissDistance()
                        .value()
                );
            }
        }

        for (const auto& encounter :
             isolated.encounters)
        {
            isolatedDistances.push_back(
                encounter.event.getMissDistance()
                    .value()
            );
        }

        bool isolatedMatches =
            !catalogDistances.empty() &&
            catalogDistances.size() ==
                isolatedDistances.size();

        if (isolatedMatches)
        {
            for (std::size_t i = 0;
                 i < catalogDistances.size();
                 ++i)
            {
                if (std::abs(
                        catalogDistances[i] -
                        isolatedDistances[i]
                    ) > 1e-8)
                {
                    isolatedMatches = false;
                }
            }
        }

        check(
            "ISOLATED PAIR AGREEMENT",
            isolatedMatches
        );

        // 11. 매우 작은 기준 거리 설정
        auto strictConfig = config;

        strictConfig.search.screeningThresholdKm =
            1e-6;

        AllPairsAnalyzer strictAnalyzer(
            strictConfig
        );

        const auto strictResult =
            strictAnalyzer.analyze(
                satellites,
                start,
                end
            );

        check(
            "THRESHOLD FILTERING",
            strictResult.encounters.empty() &&
            strictResult.statistics.outsideThreshold > 0 &&
            !strictResult.unresolved.empty()
        );

        // 12. 빈 카탈로그 및 단일 위성
        const auto empty =
            analyzer.analyze({}, start, end);

        const auto single =
            analyzer.analyze({first}, start, end);

        check(
            "EMPTY AND SINGLE SATELLITE",
            empty.statistics.totalPairs == 0 &&
            single.statistics.totalPairs == 0 &&
            empty.encounters.empty() &&
            single.encounters.empty() &&
            empty.statistics.getTotalSGP4Evaluations() == 0 &&
            single.statistics.getTotalSGP4Evaluations() == 0
        );

        // 13. 중복 NORAD ID 거부
        bool duplicateRejected = false;

        try
        {
            analyzer.analyze(
                {first, first},
                start,
                end
            );
        }
        catch (const std::invalid_argument&)
        {
            duplicateRejected = true;
        }

        check(
            "DUPLICATE NORAD ID",
            duplicateRejected
        );

        // 14. 잘못된 분석 시간 범위 거부
        bool intervalRejected = false;

        try
        {
            analyzer.analyze(
                satellites,
                end,
                start
            );
        }
        catch (const std::invalid_argument&)
        {
            intervalRejected = true;
        }

        check(
            "INVALID SEARCH INTERVAL",
            intervalRejected
        );

        // 15. 최대 위성 개수 제한
        bool limitRejected = false;

        try
        {
            auto limitedConfig = config;

            limitedConfig.maxSatellites = 2;

            AllPairsAnalyzer limited(
                limitedConfig
            );

            limited.analyze(
                satellites,
                start,
                end
            );
        }
        catch (const std::invalid_argument&)
        {
            limitRejected = true;
        }

        check(
            "SATELLITE COUNT LIMIT",
            limitRejected
        );

        // 최종 출력
        std::cout
            << "\nSatellites: "
            << stats.totalSatellites << "\n"
            << "Pairs: "
            << stats.totalPairs << "\n"
            << "Coarse Evaluations: "
            << stats.coarseEvaluations << "\n"
            << "Encounters: "
            << stats.analyzedEncounters << "\n"
            << "Unresolved: "
            << stats.unresolvedCandidates << "\n"
            << "SGP4 Evaluations: "
            << stats.getTotalSGP4Evaluations() << "\n";

        std::cout
            << "\n====================================\n"
            << "       ALL-PAIRS TEST SUMMARY\n"
            << "====================================\n"
            << "Passed: "
            << passed << " / " << total
            << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }
}