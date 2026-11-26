
#include <iostream>
#include <exception>
#include <stdexcept>
#include <cmath>
#include <vector>
#include <sstream>
#include <string>
#include <algorithm>

#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"

#include "observation/ObservationPlanner.hpp"

using namespace orbit;

// 점수 계산용 가상 관측 구간
OpticalObservationWindow createTestWindow()
{
    const auto time =
        TimeUtils::parseISO8601(
            "2026-11-26T10:00:00Z"
        );

    OpticalObservationWindow window;

    window.noradId = 25544;
    window.satelliteName = "TEST SATELLITE";
    window.observerName = "Cheonan";

    window.start.timestamp = time;

    window.end.timestamp =
        TimeUtils::addMinutes(time, 10.0);

    window.bestObservation.timestamp =
        TimeUtils::addMinutes(time, 5.0);

    auto& best = window.bestObservation;

    best.satelliteObservation.elevation = 90.0;
    best.satelliteObservation.range = 400.0;
    best.solarObservation.elevation = -18.0;
    best.eclipseState.illuminationFraction = 1.0;

    best.elevationSatisfied = true;
    best.darknessSatisfied = true;
    best.illuminationSatisfied = true;

    return window;
}

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    auto check =
        [&](const std::string& name,
            bool success)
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
        // 1. 만점 점수 계산 테스트
        // --------------------------------

        auto window = createTestWindow();

        const auto perfect =
            ObservationPlanner::calculateScore(
                window
            );

        check(
            "PERFECT SCORE",
            std::abs(
                perfect.getTotalScore() - 100.0
            ) < 1e-8
        );

        // --------------------------------
        // 2. 일반 점수 계산 테스트
        // --------------------------------

        window.bestObservation
              .satelliteObservation.elevation = 45.0;

        window.bestObservation
              .satelliteObservation.range = 800.0;

        window.bestObservation
              .solarObservation.elevation = -9.0;

        window.bestObservation
              .eclipseState.illuminationFraction = 0.5;

        window.end.timestamp =
            TimeUtils::addMinutes(
                window.start.timestamp,
                5.0
            );

        const auto halfScore =
            ObservationPlanner::calculateScore(
                window
            );

        check(
            "HALF SCORE",
            std::abs(
                halfScore.getTotalScore() - 50.0
            ) < 1e-8
        );

        // --------------------------------
        // 3. 관측 조건 논리 테스트
        // --------------------------------

        bool logicPassed = true;

        for (int mask = 0; mask < 8; ++mask)
        {
            OpticalVisibilityState state;

            state.elevationSatisfied =
                (mask & 1) != 0;

            state.darknessSatisfied =
                (mask & 2) != 0;

            state.illuminationSatisfied =
                (mask & 4) != 0;

            const bool expected =
                mask == 7;

            if (state.isVisible() != expected)
            {
                logicPassed = false;
            }
        }

        check(
            "OPTICAL CONDITION LOGIC",
            logicPassed
        );

        // --------------------------------
        // 4. 정렬 및 순위 테스트
        // --------------------------------

        std::vector<ObservationPlanEntry>
            entries(3);

        entries[0].score = halfScore;

        entries[1].score = perfect;

        entries[2].score.elevationScore = 25.0;

        ObservationPlanner::rankEntries(
            entries
        );

        check(
            "RANKING",
            entries[0].rank == 1 &&
            entries[1].rank == 2 &&
            entries[2].rank == 3 &&

            entries[0].score.getTotalScore()
                > entries[1].score.getTotalScore() &&

            entries[1].score.getTotalScore()
                > entries[2].score.getTotalScore()
        );

        // --------------------------------
        // 5. 잘못된 거리 입력 테스트
        // --------------------------------

        bool invalidScorePassed = false;

        try
        {
            auto invalid = createTestWindow();

            invalid.bestObservation
                   .satelliteObservation.range = 0.0;

            ObservationPlanner::calculateScore(
                invalid
            );
        }
        catch (const std::invalid_argument&)
        {
            invalidScorePassed = true;
        }

        check(
            "INVALID SCORE INPUT",
            invalidScorePassed
        );

        // --------------------------------
        // 6. 잘못된 설정 테스트
        // --------------------------------

        bool invalidConfigPassed = false;

        try
        {
            PassSearchConfig passConfig;
            passConfig.minElevation = 20.0;

            OpticalVisibilityConfig opticalConfig;
            opticalConfig.minElevation = 10.0;

            const ObservationPlanner invalidPlanner(
                passConfig,
                opticalConfig
            );

            (void)invalidPlanner;
        }
        catch (const std::invalid_argument&)
        {
            invalidConfigPassed = true;
        }

        check(
            "INVALID PLANNER CONFIG",
            invalidConfigPassed
        );

        // --------------------------------
        // 7. CSV 이스케이프 테스트
        // --------------------------------

        ObservationPlan csvPlan;

        ObservationPlanEntry csvEntry;

        csvEntry.rank = 1;
        csvEntry.window = createTestWindow();
        csvEntry.score = perfect;

        csvEntry.window.satelliteName =
            "TEST, \"SATELLITE\"";

        csvPlan.entries.push_back(csvEntry);

        std::ostringstream csvOutput;

        ObservationPlanner::writeCSV(
            csvPlan,
            csvOutput
        );

        const auto csvText = csvOutput.str();

        check(
            "CSV EXPORT",
            csvText.find("rank,norad_id,")
                == 0 &&

            csvText.find(
                "\"TEST, \"\"SATELLITE\"\"\""
            ) != std::string::npos
        );

        // --------------------------------
        // 8. 실제 ISS 통합 테스트
        // --------------------------------

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        const std::vector<OMM> satellites{
            iss
        };

        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        SGP4Propagator propagator;

        propagator.initialize(iss);

        const auto start =
            propagator.getEpoch();

        const auto end =
            TimeUtils::addMinutes(
                start,
                2880.0
            );

        PassSearchConfig passConfig;

        passConfig.minElevation = 10.0;

        OpticalVisibilityConfig opticalConfig;

        opticalConfig.minElevation = 10.0;

        // 통합 테스트에서 관측 구간 탐색
        // 기능을 실제로 실행하기 위한 완화 설정
        opticalConfig.maxSolarElevation = 90.0;

        opticalConfig.minIllumination = 0.01;

        ObservationPlanner planner(
            passConfig,
            opticalConfig
        );

        const auto plan =
            planner.generate(
                satellites,
                observer,
                start,
                end
            );

        // 관측 구간이 존재해야 테스트 통과
        check(
            "ISS INTEGRATION: NONEMPTY RESULT",
            plan.totalSatellites == 1 &&
            plan.totalGeometricPasses > 0 &&
            !plan.entries.empty() &&
            plan.totalOpticalWindows ==
                plan.entries.size()
        );

        bool validPlan = !plan.entries.empty();

        OpticalVisibilityAnalyzer analyzer(
            opticalConfig
        );

        for (std::size_t i = 0;
             i < plan.entries.size();
             ++i)
        {
            const auto& entry =
                plan.entries[i];

            const auto& candidate =
                entry.window;

            const double score =
                entry.score.getTotalScore();

            // 순위와 시각 범위 검사
            if (entry.rank != i + 1 ||
                candidate.noradId != iss.noradId ||

                candidate.start.timestamp < start ||
                candidate.end.timestamp > end ||

                candidate.start.timestamp >=
                    candidate.end.timestamp ||

                candidate.bestObservation.timestamp <
                    candidate.start.timestamp ||

                candidate.bestObservation.timestamp >
                    candidate.end.timestamp ||

                !std::isfinite(score) ||
                score < 0.0 ||
                score > 100.0 + 1e-8)
            {
                validPlan = false;
            }

            // 관측 조건 재계산
            const auto middleTime =
                candidate.start.timestamp
                + (candidate.end.timestamp
                    - candidate.start.timestamp) / 2;

            const auto first =
                analyzer.evaluate(
                    propagator,
                    observer,
                    candidate.start.timestamp
                );

            const auto middle =
                analyzer.evaluate(
                    propagator,
                    observer,
                    middleTime
                );

            const auto last =
                analyzer.evaluate(
                    propagator,
                    observer,
                    candidate.end.timestamp
                );

            if (!first.isVisible() ||
                !middle.isVisible() ||
                !last.isVisible())
            {
                validPlan = false;
            }

            // 점수 내림차순 검사
            if (i > 0 &&
                plan.entries[i - 1]
                    .score.getTotalScore() < score)
            {
                validPlan = false;
            }
        }

        check(
            "ISS INTEGRATION: PLAN VALIDATION",
            validPlan
        );

        // --------------------------------
        // 9. 빈 위성 목록 처리
        // --------------------------------

        const auto emptyPlan =
            planner.generate(
                std::vector<OMM>{},
                observer,
                start,
                end
            );

        check(
            "EMPTY SATELLITE LIST",
            emptyPlan.entries.empty() &&
            emptyPlan.totalSatellites == 0 &&
            emptyPlan.getTotalDurationSeconds()
                == 0.0
        );

        // --------------------------------
        // 10. 중복 위성 입력 처리
        // --------------------------------

        bool duplicatePassed = false;

        try
        {
            planner.generate(
                std::vector<OMM>{iss, iss},
                observer,
                start,
                end
            );
        }
        catch (const std::invalid_argument&)
        {
            duplicatePassed = true;
        }

        check(
            "DUPLICATE SATELLITE INPUT",
            duplicatePassed
        );

        // 최종 결과
        std::cout << "\n";

        std::cout
            << "====================================\n";

        std::cout
            << "     OBSERVATION PLANNER SUMMARY    \n";

        std::cout
            << "====================================\n";

        std::cout << "Integration Passes: "
                  << plan.totalGeometricPasses
                  << "\n";

        std::cout << "Integration Windows: "
                  << plan.totalOpticalWindows
                  << "\n";

        std::cout << "Passed: "
                  << passed
                  << " / "
                  << total
                  << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
