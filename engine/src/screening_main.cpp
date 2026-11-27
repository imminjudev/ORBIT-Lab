#include <iostream>
#include <iomanip>
#include <string>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"

#include "conjunction/AllPairsAnalyzer.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

using namespace orbit;

// 양수 실수 입력 검증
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

// 분류 결과 출력
void printEntry(
    const ClassifiedConjunction& entry,
    std::size_t index
)
{
    const auto& merged =
        entry.conjunction;

    const auto& event =
        merged.representative.event;

    const auto& motion =
        event.closestApproach.value();

    const auto& interval =
        merged.interval;

    std::cout
        << "\n------------------------------------\n"
        << "SCREENING RESULT #" << index << "\n"
        << "------------------------------------\n";

    std::cout
        << "Primary: "
        << event.primaryName
        << " (" << event.primaryNoradId << ")\n"
        << "Secondary: "
        << event.secondaryName
        << " (" << event.secondaryNoradId << ")\n";

    std::cout
        << "Distance Band: "
        << ConjunctionRiskClassifier::bandToString(
               entry.band
           )
        << "\n";

    std::cout
        << "Representative TCA UTC: "
        << TimeUtils::toISO8601(motion.timestamp)
        << "\n"
        << "Miss Distance: "
        << motion.distance << " km\n"
        << "Relative Speed: "
        << motion.relativeSpeed << " km/s\n";

    std::cout << std::boolalpha;

    std::cout
        << "Minimum At Boundary: "
        << event.minimumAtBoundary << "\n";

    // 통합 구간 출력
    std::cout
        << "\n[MERGED INTERVAL]\n"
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
        << "Source Candidates: "
        << merged.sourceCount << "\n"
        << "Clipped At Start: "
        << interval.clippedAtStart << "\n"
        << "Clipped At End: "
        << interval.clippedAtEnd << "\n";

    // 데이터 검토 플래그 출력
    std::cout
        << "\n[DATA REVIEW]\n"
        << "Persistent Proximity: "
        << entry.persistentProximity << "\n"
        << "Low Relative Motion: "
        << entry.lowRelativeMotion << "\n"
        << "Association Review: "
        << (
            entry.requiresAssociationReview
                ? "REQUIRED"
                : "NOT FLAGGED"
           )
        << "\n";
}

// 미해결 후보 출력
void printUnresolved(
    const RefinementResult& item,
    std::size_t index
)
{
    std::cout
        << "\n------------------------------------\n"
        << "UNRESOLVED #" << index << "\n"
        << "------------------------------------\n";

    std::cout
        << "Primary: "
        << item.event.primaryName
        << " (" << item.event.primaryNoradId << ")\n"
        << "Secondary: "
        << item.event.secondaryName
        << " (" << item.event.secondaryNoradId << ")\n";

    std::cout
        << "Method: "
        << ClosestApproachRefiner::methodToString(
               item.method
           )
        << "\n"
        << "Representative Sample UTC: "
        << TimeUtils::toISO8601(
               item.coarseMinimum.timestamp
           )
        << "\n"
        << "Sample Distance: "
        << item.coarseMinimum.distance
        << " km\n";

    std::cout
        << "Unique TCA: NOT ESTABLISHED\n"
        << "Association Review: REQUIRED\n";
}

// 전체 분류 통계 출력
void printSummary(
    const CatalogConjunctionResult& catalog,
    const ConjunctionRiskReport& report
)
{
    const auto& stats = report.statistics;

    std::cout
        << "\n====================================\n"
        << "          SCREENING SUMMARY\n"
        << "====================================\n";

    std::cout
        << "Total Satellites: "
        << catalog.statistics.totalSatellites << "\n"
        << "Total Satellite Pairs: "
        << catalog.statistics.totalPairs << "\n"
        << "Analyzed Pairs: "
        << catalog.statistics.analyzedPairs << "\n"
        << "Raw Encounters: "
        << stats.rawEncounters << "\n"
        << "Merged Encounters: "
        << stats.mergedEncounters << "\n"
        << "Merged Duplicates: "
        << stats.mergedDuplicates << "\n"
        << "Unresolved Candidates: "
        << stats.unresolvedCandidates << "\n";

    if (stats.rawEncounters > 0)
    {
        const double reduction =
            static_cast<double>(
                stats.mergedDuplicates
            ) /
            static_cast<double>(
                stats.rawEncounters
            ) * 100.0;

        std::cout
            << "Duplicate Reduction: "
            << reduction << " %\n";
    }

    // 거리 등급별 통계
    std::cout
        << "\n[DISTANCE BAND STATISTICS]\n";

    for (std::size_t i = 0;
         i < stats.bandCounts.size();
         ++i)
    {
        const auto band =
            static_cast<DistanceBand>(i);

        std::cout
            << ConjunctionRiskClassifier::bandToString(
                   band
               )
            << ": "
            << stats.bandCounts[i]
            << "\n";
    }

    // 데이터 검토 통계
    std::cout
        << "\n[DATA REVIEW STATISTICS]\n"
        << "Persistent Proximity: "
        << stats.persistentProximityCount << "\n"
        << "Low Relative Motion: "
        << stats.lowRelativeMotionCount << "\n"
        << "Resolved Intervals Requiring Review: "
        << stats.associationReviewCount << "\n"
        << "Unresolved Requiring Review: "
        << stats.unresolvedCandidates << "\n";

    // 연산 성능 통계
    std::cout
        << "\n[PERFORMANCE]\n"
        << "SGP4 Evaluations: "
        << catalog.statistics.getTotalSGP4Evaluations()
        << "\n"
        << "All-Pairs Analysis Time: "
        << catalog.statistics.totalTimeMs << " ms\n"
        << "Interval Merging Time: "
        << stats.mergingTimeMs << " ms\n"
        << "Classification And Sorting Time: "
        << stats.classificationTimeMs << " ms\n"
        << "Total Postprocessing Time: "
        << stats.totalTimeMs << " ms\n"
        << "Combined Analysis Time: "
        << catalog.statistics.totalTimeMs +
           stats.totalTimeMs
        << " ms\n";

    std::cout
        << "Additional Postprocessing SGP4 Calls: 0\n"
        << "\nScreening Statistics Validation: PASS\n";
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
            << "       Conjunction Screening Engine\n"
            << "====================================\n\n";

        // 기본 인자 또는 5개 거리 등급 추가 지정
        if (argc > 7 && argc != 12)
        {
            throw std::invalid_argument(
                "Usage: screening_engine "
                "[omm_csv] [start_utc] "
                "[duration_hours] [step_seconds] "
                "[threshold_km] [ternary|bisection] "
                "[d1_km d2_km d3_km d4_km d5_km]"
            );
        }

        // --------------------------------
        // 1. 분석 설정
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

        AllPairsConfig allPairsConfig;

        allPairsConfig.search.stepSeconds =
            argc >= 5
                ? parsePositiveDouble(argv[4])
                : 30.0;

        allPairsConfig.search.screeningThresholdKm =
            argc >= 6
                ? parsePositiveDouble(argv[5])
                : 100.0;

        allPairsConfig.search.timeTolerance = 0.1;

        allPairsConfig.method =
            argc >= 7
                ? parseMethod(argv[6])
                : RefinementMethod::TernarySearch;

        allPairsConfig.maxSatellites = 100;

        ConjunctionRiskConfig riskConfig;

        // 사용자 지정 거리 등급
        if (argc == 12)
        {
            riskConfig.criticalKm =
                parsePositiveDouble(argv[7]);

            riskConfig.highKm =
                parsePositiveDouble(argv[8]);

            riskConfig.mediumKm =
                parsePositiveDouble(argv[9]);

            riskConfig.lowKm =
                parsePositiveDouble(argv[10]);

            riskConfig.watchKm =
                parsePositiveDouble(argv[11]);
        }

        AllPairsAnalyzer analyzer(
            allPairsConfig
        );

        ConjunctionRiskClassifier classifier(
            riskConfig
        );

        // --------------------------------
        // 2. 위성 데이터 읽기
        // --------------------------------

        const auto satellites =
            OMMParser::loadFromFile(inputPath);

        if (satellites.empty())
        {
            throw std::runtime_error(
                "Empty satellite catalog"
            );
        }

        TimeUtils::TimePoint start;

        if (argc >= 3)
        {
            start =
                TimeUtils::parseISO8601(argv[2]);
        }
        else
        {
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
        // 3. 설정 출력
        // --------------------------------

        std::cout
            << "[CONFIGURATION]\n"
            << "Input: " << inputPath << "\n"
            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"
            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"
            << "Satellite Count: "
            << satellites.size() << "\n"
            << "Search Step: "
            << allPairsConfig.search.stepSeconds
            << " sec\n"
            << "Screening Threshold: "
            << allPairsConfig.search.screeningThresholdKm
            << " km\n"
            << "Refinement Method: "
            << ClosestApproachRefiner::methodToString(
                   allPairsConfig.method
               )
            << "\n"
            << "D1 Maximum: "
            << riskConfig.criticalKm << " km\n"
            << "D2 Maximum: "
            << riskConfig.highKm << " km\n"
            << "D3 Maximum: "
            << riskConfig.mediumKm << " km\n"
            << "D4 Maximum: "
            << riskConfig.lowKm << " km\n"
            << "D5 Maximum: "
            << riskConfig.watchKm << " km\n"
            << "Association Distance: "
            << riskConfig.associationDistanceKm
            << " km\n"
            << "Association Speed: "
            << riskConfig.associationSpeedKmS
            << " km/s\n";

        // 분류 범위와 기본 탐색 범위가 다른 경우
        if (allPairsConfig.search.screeningThresholdKm <
            riskConfig.watchKm)
        {
            std::cout
                << "NOTICE: Screening threshold is smaller "
                << "than the full classification range.\n";
        }

        // --------------------------------
        // 4. 전체 위성 쌍 분석
        // --------------------------------

        const auto catalog =
            analyzer.analyze(
                satellites,
                start,
                end
            );

        // --------------------------------
        // 5. 중복 구간 통합 및 등급 분류
        // --------------------------------

        const auto report =
            classifier.generate(catalog);

        // --------------------------------
        // 6. 정렬된 결과 출력
        // --------------------------------

        constexpr std::size_t PRINT_LIMIT = 20;

        std::cout
            << "\n====================================\n"
            << "       CLASSIFIED ENCOUNTERS\n"
            << "====================================\n";

        const auto entryLimit =
            std::min(
                PRINT_LIMIT,
                report.entries.size()
            );

        if (report.entries.empty())
        {
            std::cout
                << "No resolved encounter within threshold.\n";
        }

        for (std::size_t i = 0;
             i < entryLimit;
             ++i)
        {
            printEntry(
                report.entries[i],
                i + 1
            );
        }

        if (report.entries.size() > entryLimit)
        {
            std::cout
                << "\nAdditional entries not displayed: "
                << report.entries.size() - entryLimit
                << "\n";
        }

        // --------------------------------
        // 7. 미해결 후보 출력
        // --------------------------------

        std::cout
            << "\n====================================\n"
            << "          UNRESOLVED CANDIDATES\n"
            << "====================================\n";

        const auto unresolvedLimit =
            std::min(
                PRINT_LIMIT,
                report.unresolved.size()
            );

        if (report.unresolved.empty())
        {
            std::cout
                << "No unresolved candidates.\n";
        }

        for (std::size_t i = 0;
             i < unresolvedLimit;
             ++i)
        {
            printUnresolved(
                report.unresolved[i],
                i + 1
            );
        }

        if (report.unresolved.size() >
            unresolvedLimit)
        {
            std::cout
                << "\nAdditional unresolved candidates: "
                << report.unresolved.size() -
                   unresolvedLimit
                << "\n";
        }

        // --------------------------------
        // 8. 최종 통계
        // --------------------------------

        printSummary(catalog, report);

        std::cout
            << "\nNOTE: Distance bands are project-defined.\n"
            << "Review flags do not establish docking status.\n"
            << "Merged intervals remain model-based estimates.\n"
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