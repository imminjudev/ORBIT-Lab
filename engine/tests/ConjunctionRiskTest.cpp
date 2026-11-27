#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <exception>

#include "conjunction/ConjunctionRiskClassifier.hpp"
#include "conjunction/ConjunctionIntervalMerger.hpp"

using namespace orbit;

// 가상 근접 접근 이벤트 생성
ConjunctionCharacteristics createEncounter(
    int primaryId,
    int secondaryId,
    double distance,
    double relativeSpeed,
    int entrySeconds,
    int exitSeconds,
    int tcaSeconds
)
{
    const auto origin =
        TimeUtils::parseISO8601(
            "2026-11-27T00:00:00Z"
        );

    RelativeMotion motion;

    motion.primaryNoradId = primaryId;
    motion.secondaryNoradId = secondaryId;
    motion.distance = distance;
    motion.relativeSpeed = relativeSpeed;

    motion.timestamp =
        origin + std::chrono::seconds(tcaSeconds);

    motion.relativePosition =
        Vector3(distance, 0.0, 0.0);

    motion.relativeVelocity =
        Vector3(0.0, relativeSpeed, 0.0);

    ConjunctionCharacteristics result;

    result.event.primaryNoradId = primaryId;
    result.event.secondaryNoradId = secondaryId;

    result.event.primaryName =
        "SAT-" + std::to_string(primaryId);

    result.event.secondaryName =
        "SAT-" + std::to_string(secondaryId);

    result.event.searchStart = origin;

    result.event.searchEnd =
        origin + std::chrono::seconds(100);

    result.event.screeningThresholdKm = 100.0;
    result.event.closestApproach = motion;
    result.event.refined = true;

    result.event.minimumAtBoundary =
        tcaSeconds == 0 || tcaSeconds == 100;

    result.geometry.motion = motion;

    EncounterInterval interval;

    interval.entryTime =
        origin + std::chrono::seconds(entrySeconds);

    interval.exitTime =
        origin + std::chrono::seconds(exitSeconds);

    interval.clippedAtStart =
        entrySeconds == 0;

    interval.clippedAtEnd =
        exitSeconds == 100;

    result.interval = interval;

    return result;
}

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

        std::cout
            << "[" << name << "] "
            << (success ? "PASS" : "FAIL")
            << "\n";
    };

    try
    {
        ConjunctionRiskClassifier classifier;

        // 1. 거리 등급 경계값 검증
        check(
            "DISTANCE BAND BOUNDARIES",
            classifier.classifyDistance(0.0) ==
                DistanceBand::CriticalDistance &&
            classifier.classifyDistance(1.0) ==
                DistanceBand::CriticalDistance &&
            classifier.classifyDistance(1.001) ==
                DistanceBand::HighProximity &&
            classifier.classifyDistance(5.0) ==
                DistanceBand::HighProximity &&
            classifier.classifyDistance(5.001) ==
                DistanceBand::MediumProximity &&
            classifier.classifyDistance(10.0) ==
                DistanceBand::MediumProximity &&
            classifier.classifyDistance(10.001) ==
                DistanceBand::LowProximity &&
            classifier.classifyDistance(50.0) ==
                DistanceBand::LowProximity &&
            classifier.classifyDistance(50.001) ==
                DistanceBand::Watch &&
            classifier.classifyDistance(100.0) ==
                DistanceBand::Watch &&
            classifier.classifyDistance(100.001) ==
                DistanceBand::Outside
        );

        // 테스트용 원본 후보
        const auto first =
            createEncounter(
                10001, 10002,
                5.0, 2.0,
                10, 40, 20
            );

        const auto second =
            createEncounter(
                10001, 10002,
                0.5, 2.0,
                25, 60, 35
            );

        const auto third =
            createEncounter(
                10001, 10002,
                3.0, 2.0,
                50, 80, 65
            );

        // 2. 연속적으로 겹치는 구간 통합
        const auto merged =
            ConjunctionIntervalMerger::merge({
                third, first, second
            });

        check(
            "CHAIN INTERVAL MERGING",
            merged.size() == 1 &&
            merged[0].sourceCount == 3 &&
            merged[0].interval.entryTime ==
                first.interval->entryTime &&
            merged[0].interval.exitTime ==
                third.interval->exitTime &&
            std::abs(
                merged[0].interval.getDurationSeconds()
                - 70.0
            ) < 1e-8
        );

        // 3. 가장 작은 최근접 거리 보존
        check(
            "REPRESENTATIVE TCA",
            merged.size() == 1 &&
            merged[0].representative.event
                .getMissDistance().value() == 0.5 &&
            merged[0].representative.event.getTCA() ==
                second.event.getTCA() &&
            merged[0].representative.interval
                ->entryTime ==
                    second.interval->entryTime
        );

        // 4. 서로 분리된 구간은 유지
        const auto separate =
            createEncounter(
                10001, 10002,
                3.0, 2.0,
                70, 90, 80
            );

        const auto disjoint =
            ConjunctionIntervalMerger::merge({
                first, separate
            });

        check(
            "DISJOINT INTERVALS",
            disjoint.size() == 2
        );

        // 5. 맞닿은 구간 통합
        const auto touching =
            createEncounter(
                10001, 10002,
                2.0, 2.0,
                40, 60, 50
            );

        const auto touchingResult =
            ConjunctionIntervalMerger::merge({
                first, touching
            });

        check(
            "TOUCHING INTERVALS",
            touchingResult.size() == 1 &&
            touchingResult[0].sourceCount == 2
        );

        // 6. 서로 다른 위성 쌍은 통합하지 않음
        const auto differentPair =
            createEncounter(
                10001, 10003,
                20.0, 8.0,
                15, 45, 30
            );

        const auto differentResult =
            ConjunctionIntervalMerger::merge({
                first, differentPair
            });

        check(
            "DIFFERENT SATELLITE PAIRS",
            differentResult.size() == 2
        );

        // 7. 위성 쌍 순서가 반대인 경우
        const auto reversed =
            createEncounter(
                10002, 10001,
                0.2, 1.0,
                20, 50, 30
            );

        const auto reversedResult =
            ConjunctionIntervalMerger::merge({
                first, reversed
            });

        check(
            "REVERSED PAIR",
            reversedResult.size() == 1 &&
            reversedResult[0].sourceCount == 2 &&
            reversedResult[0].representative.event
                .primaryNoradId == 10002 &&
            reversedResult[0].representative.event
                .getMissDistance().value() == 0.2
        );

        // 8. 전체 기간 지속적 근접 상태
        const auto persistent =
            createEncounter(
                10001, 10002,
                0.006, 0.000007,
                0, 100, 50
            );

        const auto persistentMerged =
            ConjunctionIntervalMerger::merge({
                persistent
            });

        const auto persistentClass =
            classifier.classify(
                persistentMerged.at(0)
            );

        check(
            "PERSISTENT PROXIMITY",
            persistentClass.persistentProximity &&
            persistentClass.lowRelativeMotion &&
            persistentClass.requiresAssociationReview &&
            persistentClass.band ==
                DistanceBand::CriticalDistance
        );

        // 9. 짧은 근접 구간의 작은 상대 운동
        const auto slow =
            createEncounter(
                10004, 10005,
                0.5, 0.001,
                30, 40, 35
            );

        const auto slowClass =
            classifier.classify(
                ConjunctionIntervalMerger::merge({
                    slow
                }).at(0)
            );

        check(
            "LOW RELATIVE MOTION REVIEW",
            !slowClass.persistentProximity &&
            slowClass.lowRelativeMotion &&
            slowClass.requiresAssociationReview
        );

        // 10. 일반 근접 접근 분류
        const auto ordinary =
            classifier.classify(
                ConjunctionIntervalMerger::merge({
                    differentPair
                }).at(0)
            );

        check(
            "ORDINARY PROXIMITY",
            ordinary.band ==
                DistanceBand::LowProximity &&
            !ordinary.persistentProximity &&
            !ordinary.lowRelativeMotion &&
            !ordinary.requiresAssociationReview
        );

        // 11. 전체 기간 근접 상태이지만
        //     거리와 상대 속도가 작은 것은 아닌 경우
        const auto persistentFar =
            createEncounter(
                10006, 10007,
                80.0, 1.0,
                0, 100, 50
            );

        const auto persistentFarClass =
            classifier.classify(
                ConjunctionIntervalMerger::merge({
                    persistentFar
                }).at(0)
            );

        check(
            "INDEPENDENT REVIEW FLAGS",
            persistentFarClass.persistentProximity &&
            !persistentFarClass.lowRelativeMotion &&
            persistentFarClass.requiresAssociationReview &&
            persistentFarClass.band ==
                DistanceBand::Watch
        );

        // 12. 사용자 지정 거리 등급
        ConjunctionRiskConfig customConfig;

        customConfig.criticalKm = 0.1;
        customConfig.highKm = 1.0;
        customConfig.mediumKm = 5.0;
        customConfig.lowKm = 20.0;
        customConfig.watchKm = 50.0;

        ConjunctionRiskClassifier custom(
            customConfig
        );

        check(
            "CUSTOM DISTANCE THRESHOLDS",
            custom.classifyDistance(0.5) ==
                DistanceBand::HighProximity &&
            custom.classifyDistance(30.0) ==
                DistanceBand::Watch
        );

        // 13. 잘못된 거리 등급 설정 거부
        bool configRejected = false;

        try
        {
            ConjunctionRiskConfig invalid;

            invalid.highKm = 0.5;

            const ConjunctionRiskClassifier
                invalidClassifier(invalid);

            (void)invalidClassifier;
        }
        catch (const std::invalid_argument&)
        {
            configRejected = true;
        }

        check(
            "INVALID CONFIGURATION",
            configRejected
        );

        // 14. 잘못된 거리 입력 거부
        bool negativeRejected = false;
        bool nanRejected = false;

        try
        {
            classifier.classifyDistance(-1.0);
        }
        catch (const std::invalid_argument&)
        {
            negativeRejected = true;
        }

        try
        {
            classifier.classifyDistance(
                std::numeric_limits<double>::quiet_NaN()
            );
        }
        catch (const std::invalid_argument&)
        {
            nanRejected = true;
        }

        check(
            "INVALID DISTANCE INPUT",
            negativeRejected && nanRejected
        );

        // 15. 잘못된 시간 구간 거부
        bool intervalRejected = false;

        try
        {
            auto invalid = first;

            invalid.interval->entryTime =
                invalid.interval->exitTime +
                std::chrono::seconds(1);

            ConjunctionIntervalMerger::merge({
                invalid
            });
        }
        catch (const std::invalid_argument&)
        {
            intervalRejected = true;
        }

        check(
            "INVALID INTERVAL",
            intervalRejected
        );

        // 16. 전체 카탈로그 후처리
        CatalogConjunctionResult catalog;

        catalog.searchStart =
            first.event.searchStart;

        catalog.searchEnd =
            first.event.searchEnd;

        catalog.config.search.screeningThresholdKm =
            100.0;

        catalog.encounters = {
            differentPair,
            first,
            second
        };

        // 가상의 미해결 후보 추가
        RefinementResult unresolved;

        unresolved.method =
            RefinementMethod::SampledPlateau;

        unresolved.event.primaryNoradId = 10008;
        unresolved.event.secondaryNoradId = 10009;

        unresolved.event.searchStart =
            catalog.searchStart;

        unresolved.event.searchEnd =
            catalog.searchEnd;

        unresolved.event.screeningThresholdKm = 100.0;

        unresolved.coarseMinimum.primaryNoradId =
            10008;

        unresolved.coarseMinimum.secondaryNoradId =
            10009;

        unresolved.coarseMinimum.timestamp =
            catalog.searchStart;

        unresolved.coarseMinimum.distance = 0.0;

        unresolved.event.closestApproach =
            unresolved.coarseMinimum;

        catalog.unresolved.push_back(
            unresolved
        );

        const auto report =
            classifier.generate(catalog);

        check(
            "CATALOG CLASSIFICATION",
            report.statistics.rawEncounters == 3 &&
            report.statistics.mergedEncounters == 2 &&
            report.statistics.mergedDuplicates == 1 &&
            report.entries.size() == 2 &&
            report.statistics.bandCounts[0] == 1 &&
            report.statistics.bandCounts[3] == 1
        );

        // 17. 등급 우선순위 정렬
        check(
            "PRIORITY SORTING",
            report.entries.size() == 2 &&
            report.entries[0].band ==
                DistanceBand::CriticalDistance &&
            report.entries[1].band ==
                DistanceBand::LowProximity
        );

        // 18. 미해결 후보 보존
        check(
            "UNRESOLVED PRESERVATION",
            report.unresolved.size() == 1 &&
            report.statistics.unresolvedCandidates == 1 &&
            report.unresolved[0].method ==
                RefinementMethod::SampledPlateau &&
            !report.unresolved[0].converged
        );

        // 19. 빈 결과 처리
        catalog.encounters.clear();
        catalog.unresolved.clear();

        const auto empty =
            classifier.generate(catalog);

        check(
            "EMPTY CATALOG RESULT",
            empty.entries.empty() &&
            empty.unresolved.empty() &&
            empty.statistics.rawEncounters == 0 &&
            empty.statistics.mergedEncounters == 0 &&
            empty.statistics.mergedDuplicates == 0
        );

        std::cout
            << "\nRaw Encounters: "
            << report.statistics.rawEncounters
            << "\nMerged Encounters: "
            << report.statistics.mergedEncounters
            << "\nMerged Duplicates: "
            << report.statistics.mergedDuplicates
            << "\nUnresolved: "
            << report.statistics.unresolvedCandidates
            << "\n";

        std::cout
            << "\n====================================\n"
            << "    CONJUNCTION CLASSIFICATION TEST\n"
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
            << error.what() << "\n";

        return 1;
    }
}