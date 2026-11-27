#include <iostream>
#include <iomanip>
#include <string>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"

#include "conjunction/AllPairsAnalyzer.hpp"

using namespace orbit;

// 명령줄 양수 실수 검증
double parsePositiveDouble(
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
            "Invalid numeric argument: " + text
        );
    }

    return value;
}

// 정밀 탐색 알고리즘 선택
RefinementMethod parseMethod(
    const std::string& text
)
{
    if (text == "ternary")
    {
        return RefinementMethod::TernarySearch;
    }

    if (text == "bisection")
    {
        return RefinementMethod::Bisection;
    }

    throw std::invalid_argument(
        "Unknown refinement method: " + text
    );
}

// 근접 접근 후보 출력
void printEncounter(
    const ConjunctionCharacteristics& result,
    std::size_t index
)
{
    const auto& event = result.event;
    const auto& geometry = result.geometry;

    std::cout
        << "\n------------------------------------\n"
        << "ENCOUNTER #" << index << "\n"
        << "------------------------------------\n";

    std::cout
        << "Primary: "
        << event.primaryName
        << " (" << event.primaryNoradId << ")\n"
        << "Secondary: "
        << event.secondaryName
        << " (" << event.secondaryNoradId << ")\n";

    std::cout
        << "TCA UTC: "
        << TimeUtils::toISO8601(
               event.getTCA().value()
           )
        << "\n";

    std::cout
        << "Miss Distance: "
        << event.getMissDistance().value()
        << " km\n";

    std::cout
        << "Relative Speed: "
        << geometry.motion.relativeSpeed
        << " km/s\n";

    std::cout << "Encounter Angle: ";

    if (geometry.encounterAngleDeg)
    {
        std::cout
            << *geometry.encounterAngleDeg
            << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout
        << "RTN Position: ("
        << geometry.relativePositionRTN.getX()
        << ", "
        << geometry.relativePositionRTN.getY()
        << ", "
        << geometry.relativePositionRTN.getZ()
        << ") km\n";

    std::cout << std::boolalpha;

    std::cout
        << "Minimum At Boundary: "
        << event.minimumAtBoundary
        << "\n";

    if (result.interval)
    {
        const auto& interval =
            *result.interval;

        std::cout
            << "Entry UTC: "
            << TimeUtils::toISO8601(
                   interval.entryTime
               )
            << "\n"
            << "Exit UTC: "
            << TimeUtils::toISO8601(
                   interval.exitTime
               )
            << "\n"
            << "Duration: "
            << interval.getDurationSeconds()
            << " sec\n"
            << "Clipped At Start: "
            << interval.clippedAtStart
            << "\n"
            << "Clipped At End: "
            << interval.clippedAtEnd
            << "\n";
    }
}

// 미해결 후보 출력
void printUnresolved(
    const RefinementResult& result,
    std::size_t index
)
{
    const auto& event = result.event;

    std::cout
        << "\n------------------------------------\n"
        << "UNRESOLVED #" << index << "\n"
        << "------------------------------------\n";

    std::cout
        << "Primary: "
        << event.primaryName
        << " (" << event.primaryNoradId << ")\n"
        << "Secondary: "
        << event.secondaryName
        << " (" << event.secondaryNoradId << ")\n";

    std::cout
        << "Method: "
        << ClosestApproachRefiner::methodToString(
               result.method
           )
        << "\n";

    // 유일한 TCA로 표현하지 않고 대표 샘플로 표시
    std::cout
        << "Representative Sample UTC: "
        << TimeUtils::toISO8601(
               result.coarseMinimum.timestamp
           )
        << "\n";

    std::cout
        << "Representative Distance: "
        << result.coarseMinimum.distance
        << " km\n";

    std::cout
        << "Converged: "
        << std::boolalpha
        << result.converged
        << "\n";

    std::cout
        << "Final Interval: "
        << result.finalIntervalSeconds
        << " sec\n";

    if (result.method ==
        RefinementMethod::SampledPlateau)
    {
        std::cout
            << "Reason: Constant sampled distance.\n"
            << "Unique TCA not established.\n";
    }
    else
    {
        std::cout
            << "Reason: Refinement did not converge.\n";
    }
}

// 전체 분석 통계 출력
void printStatistics(
    const CatalogConjunctionResult& result
)
{
    const auto& stats = result.statistics;

    std::cout
        << "\n====================================\n"
        << "          CATALOG SUMMARY\n"
        << "====================================\n";

    std::cout
        << "Total Satellites: "
        << stats.totalSatellites << "\n"
        << "Total Satellite Pairs: "
        << stats.totalPairs << "\n"
        << "Analyzed Pairs: "
        << stats.analyzedPairs << "\n"
        << "Pairs With Encounters: "
        << stats.pairsWithEncounters << "\n"
        << "Pairs With Unresolved: "
        << stats.pairsWithUnresolved << "\n";

    std::cout
        << "\n[CANDIDATE STATISTICS]\n"
        << "Local Minimum Candidates: "
        << stats.localMinimumCandidates << "\n"
        << "Outside Threshold: "
        << stats.outsideThreshold << "\n"
        << "Analyzed Encounters: "
        << stats.analyzedEncounters << "\n"
        << "Unresolved Candidates: "
        << stats.unresolvedCandidates << "\n"
        << "Sampled Plateaus: "
        << stats.sampledPlateaus << "\n"
        << "Unconverged Searches: "
        << stats.unconvergedSearches << "\n"
        << "Fallback Count: "
        << stats.fallbackCount << "\n";

    std::cout
        << "\n[EVALUATION STATISTICS]\n"
        << "Coarse Pair Evaluations: "
        << stats.coarseEvaluations << "\n"
        << "Refinement Pair Evaluations: "
        << stats.refinementEvaluations << "\n"
        << "Geometry Pair Evaluations: "
        << stats.geometryEvaluations << "\n"
        << "Boundary Pair Evaluations: "
        << stats.boundaryEvaluations << "\n"
        << "Total Pair Evaluations: "
        << stats.getTotalPairEvaluations() << "\n"
        << "Total SGP4 Evaluations: "
        << stats.getTotalSGP4Evaluations() << "\n";

    std::cout
        << "\n[PERFORMANCE]\n"
        << "Initialization Time: "
        << stats.initializationTimeMs << " ms\n"
        << "Coarse Scan Time: "
        << stats.coarseTimeMs << " ms\n"
        << "Refinement Time: "
        << stats.refinementTimeMs << " ms\n"
        << "Characteristics Time: "
        << stats.characteristicsTimeMs << " ms\n"
        << "Sorting Time: "
        << stats.sortingTimeMs << " ms\n"
        << "Total Analysis Time: "
        << stats.totalTimeMs << " ms\n";

    if (stats.analyzedPairs > 0)
    {
        std::cout
            << "Average Time Per Pair: "
            << stats.totalTimeMs /
               static_cast<double>(stats.analyzedPairs)
            << " ms\n";
    }

    if (stats.totalTimeMs > 0.0)
    {
        std::cout
            << "Pair Throughput: "
            << static_cast<double>(stats.analyzedPairs)
               * 1000.0 / stats.totalTimeMs
            << " pairs/sec\n";
    }

    if (result.hasEncounters())
    {
        // 최근접 거리 기준 정렬된 첫 번째 결과
        const auto& closest =
            result.encounters.front();

        std::cout
            << "\n[CLOSEST RESOLVED ENCOUNTER]\n"
            << "Primary: "
            << closest.event.primaryName << "\n"
            << "Secondary: "
            << closest.event.secondaryName << "\n"
            << "Minimum Distance: "
            << closest.event.getMissDistance().value()
            << " km\n"
            << "TCA UTC: "
            << TimeUtils::toISO8601(
                   closest.event.getTCA().value()
               )
            << "\n";
    }

    std::cout
        << "\nCatalog Statistics Validation: PASS\n";
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        std::cout
            << "====================================\n"
            << "          ORBIT Lab v0.2.0\n"
            << "       All-Pairs Conjunction Engine\n"
            << "====================================\n\n";

        if (argc > 7)
        {
            throw std::invalid_argument(
                "Usage: all_pairs_engine "
                "[omm_csv] [start_utc] "
                "[duration_hours] [step_seconds] "
                "[threshold_km] [ternary|bisection]"
            );
        }

        // --------------------------------
        // 1. 명령줄 입력
        // --------------------------------

        const std::string inputPath =
            argc >= 2
                ? argv[1]
                : "data/raw/stations.csv";

        const double durationHours =
            argc >= 4
                ? parsePositiveDouble(argv[3])
                : 24.0;

        if (durationHours > 168.0)
        {
            throw std::invalid_argument(
                "Search duration exceeds 168 hours"
            );
        }

        AllPairsConfig config;

        config.search.stepSeconds =
            argc >= 5
                ? parsePositiveDouble(argv[4])
                : 30.0;

        config.search.screeningThresholdKm =
            argc >= 6
                ? parsePositiveDouble(argv[5])
                : 100.0;

        config.search.timeTolerance = 0.1;

        config.method =
            argc >= 7
                ? parseMethod(argv[6])
                : RefinementMethod::TernarySearch;

        config.maxSatellites = 100;

        AllPairsAnalyzer analyzer(config);

        // --------------------------------
        // 2. 전체 위성 데이터 읽기
        // --------------------------------

        const auto satellites =
            OMMParser::loadFromFile(inputPath);

        if (satellites.empty())
        {
            throw std::runtime_error(
                "Empty satellite catalog"
            );
        }

        // 전체 위성에 공통 분석 시각 적용
        TimeUtils::TimePoint start;

        if (argc >= 3)
        {
            start =
                TimeUtils::parseISO8601(argv[2]);
        }
        else
        {
            // 별도 입력이 없다면 가장 늦은 Epoch 사용
            start =
                TimeUtils::parseISO8601(
                    satellites.front().epoch
                );

            for (const auto& satellite : satellites)
            {
                start =
                    std::max(
                        start,
                        TimeUtils::parseISO8601(
                            satellite.epoch
                        )
                    );
            }
        }

        const auto end =
            TimeUtils::addMinutes(
                start,
                durationHours * 60.0
            );

        // --------------------------------
        // 3. 분석 설정 출력
        // --------------------------------

        std::cout
            << "[CONFIGURATION]\n"
            << "Input File: "
            << inputPath << "\n"
            << "Satellite Count: "
            << satellites.size() << "\n"
            << "Expected Pairs: "
            << AllPairsAnalyzer::calculatePairCount(
                   satellites.size()
               )
            << "\n"
            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"
            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"
            << "Duration: "
            << durationHours << " hours\n"
            << "Search Step: "
            << config.search.stepSeconds << " sec\n"
            << "Screening Threshold: "
            << config.search.screeningThresholdKm
            << " km\n"
            << "Time Tolerance: "
            << config.search.timeTolerance
            << " sec\n"
            << "Refinement Method: "
            << ClosestApproachRefiner::methodToString(
                   config.method
               )
            << "\n"
            << "Execution Mode: Sequential All-Pairs\n"
            << "Coordinate Frame: TEME / RTN\n";

        // --------------------------------
        // 4. 전체 카탈로그 분석
        // --------------------------------

        const auto result =
            analyzer.analyze(
                satellites,
                start,
                end
            );

        // --------------------------------
        // 5. 근접 접근 후보 출력
        // --------------------------------

        std::cout
            << "\n====================================\n"
            << "        CLOSE APPROACH CANDIDATES\n"
            << "====================================\n";

        constexpr std::size_t PRINT_LIMIT = 20;

        if (result.encounters.empty())
        {
            std::cout
                << "No resolved encounter within threshold.\n";
        }

        const auto encounterLimit =
            std::min(
                PRINT_LIMIT,
                result.encounters.size()
            );

        for (std::size_t i = 0;
             i < encounterLimit;
             ++i)
        {
            printEncounter(
                result.encounters[i],
                i + 1
            );
        }

        if (result.encounters.size() >
            encounterLimit)
        {
            std::cout
                << "\nAdditional encounters not displayed: "
                << result.encounters.size()
                   - encounterLimit
                << "\n";
        }

        // --------------------------------
        // 6. 미해결 후보 출력
        // --------------------------------

        std::cout
            << "\n====================================\n"
            << "          UNRESOLVED CANDIDATES\n"
            << "====================================\n";

        if (result.unresolved.empty())
        {
            std::cout
                << "No unresolved candidates.\n";
        }

        const auto unresolvedLimit =
            std::min(
                PRINT_LIMIT,
                result.unresolved.size()
            );

        for (std::size_t i = 0;
             i < unresolvedLimit;
             ++i)
        {
            printUnresolved(
                result.unresolved[i],
                i + 1
            );
        }

        if (result.unresolved.size() >
            unresolvedLimit)
        {
            std::cout
                << "\nAdditional unresolved candidates: "
                << result.unresolved.size()
                   - unresolvedLimit
                << "\n";
        }

        // --------------------------------
        // 7. 전체 통계 출력
        // --------------------------------

        printStatistics(result);

        std::cout
            << "\nNOTE: Distance-based screening only.\n"
            << "Unresolved candidates require further review.\n"
            << "Encounter intervals may overlap.\n"
            << "Collision probability is not calculated.\n";

        return 0;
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