#include <iostream>
#include <cmath>
#include <chrono>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

#include "satellite/SatelliteState.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"
#include "conjunction/EncounterAnalyzer.hpp"

using namespace orbit;

bool nearlyEqual(
    double actual,
    double expected,
    double tolerance = 1e-8
)
{
    return std::abs(actual - expected)
        <= tolerance;
}

double secondsBetween(
    const TimeUtils::TimePoint& start,
    const TimeUtils::TimePoint& end
)
{
    return std::chrono::duration<double>(
        end - start
    ).count();
}

// 수학적 정답을 알고 있는 가상 상대 운동
std::pair<SatelliteState, SatelliteState> createStates(
    const TimeUtils::TimePoint& origin,
    const TimeUtils::TimePoint& time,
    double expectedTCA,
    double missDistance
)
{
    const double t =
        secondsBetween(origin, time);

    SatelliteState primary;
    SatelliteState secondary;

    primary.noradId = 10001;
    secondary.noradId = 10002;

    primary.timestamp = time;
    secondary.timestamp = time;

    primary.position =
        Vector3(7000.0, 7.0 * t, 0.0);

    primary.velocity =
        Vector3(0.0, 7.0, 0.0);

    secondary.position =
        primary.position +
        Vector3(
            2.0 * (t - expectedTCA),
            missDistance,
            0.0
        );

    secondary.velocity =
        primary.velocity +
        Vector3(2.0, 0.0, 0.0);

    return {primary, secondary};
}

// 샘플링 -> TCA 정밀화 -> 근접 특성 분석
ConjunctionCharacteristics runSynthetic(
    const TimeUtils::TimePoint& origin,
    double expectedTCA,
    double missDistance,
    double threshold
)
{
    ConjunctionSearchConfig config;

    config.stepSeconds = 10.0;
    config.screeningThresholdKm = threshold;
    config.timeTolerance = 0.1;

    ConjunctionDetector detector(config);

    ClosestApproachRefiner refiner(0.1);
    EncounterAnalyzer analyzer(0.1);

    ClosestApproachRefiner::Evaluator evaluator =
        [&](const TimeUtils::TimePoint& time)
    {
        const auto states =
            createStates(
                origin,
                time,
                expectedTCA,
                missDistance
            );

        return RelativeMotionCalculator::calculate(
            states.first,
            states.second
        );
    };

    // 기본 탐색: 0초, 10초, 20초
    std::vector<RelativeMotion> samples;

    for (int i = 0; i <= 2; ++i)
    {
        samples.push_back(
            evaluator(
                origin +
                std::chrono::seconds(i * 10)
            )
        );
    }

    const auto scan =
        detector.analyzeSamples(samples);

    const auto refinement =
        refiner.refine(
            scan,
            scan.localMinima.at(0),
            evaluator,
            RefinementMethod::Bisection
        );

    const auto states =
        createStates(
            origin,
            refinement.event.getTCA().value(),
            expectedTCA,
            missDistance
        );

    return analyzer.analyze(
        scan,
        refinement,
        states.first,
        states.second,
        evaluator
    );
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

        std::cout << "[" << name << "] "
                  << (success ? "PASS" : "FAIL")
                  << "\n";
    };

    try
    {
        const auto origin =
            TimeUtils::parseISO8601(
                "2026-11-27T00:00:00Z"
            );

        SatelliteState primary;

        primary.noradId = 10001;
        primary.timestamp = origin;

        primary.position =
            Vector3(7000.0, 0.0, 0.0);

        primary.velocity =
            Vector3(0.0, 7.0, 0.0);

        // 1. RTN 축 방향 검증
        const auto frame =
            EncounterAnalyzer::createRTNFrame(
                primary
            );

        check(
            "RTN BASIS",
            nearlyEqual(frame.radial.getX(), 1.0) &&
            nearlyEqual(frame.transverse.getY(), 1.0) &&
            nearlyEqual(frame.normal.getZ(), 1.0)
        );

        // 2. 세 축의 단위 벡터 및 직교성
        check(
            "RTN ORTHONORMALITY",
            nearlyEqual(
                frame.radial.magnitude(), 1.0
            ) &&
            nearlyEqual(
                frame.transverse.magnitude(), 1.0
            ) &&
            nearlyEqual(
                frame.normal.magnitude(), 1.0
            ) &&
            nearlyEqual(
                frame.radial.dot(frame.transverse), 0.0
            ) &&
            nearlyEqual(
                frame.radial.dot(frame.normal), 0.0
            ) &&
            nearlyEqual(
                frame.transverse.dot(frame.normal), 0.0
            )
        );

        // 3. RTN 벡터 투영
        const auto projection =
            EncounterAnalyzer::projectToRTN(
                Vector3(3.0, 4.0, 12.0),
                frame
            );

        check(
            "RTN PROJECTION",
            nearlyEqual(projection.getX(), 3.0) &&
            nearlyEqual(projection.getY(), 4.0) &&
            nearlyEqual(projection.getZ(), 12.0) &&
            nearlyEqual(projection.magnitude(), 13.0)
        );

        // 4. 회전된 RTN 좌표계
        auto rotatedPrimary = primary;

        rotatedPrimary.position =
            Vector3(0.0, 7000.0, 0.0);

        rotatedPrimary.velocity =
            Vector3(-7.0, 0.0, 0.0);

        const auto rotatedFrame =
            EncounterAnalyzer::createRTNFrame(
                rotatedPrimary
            );

        const auto rotatedProjection =
            EncounterAnalyzer::projectToRTN(
                Vector3(3.0, 4.0, 12.0),
                rotatedFrame
            );

        check(
            "ROTATED RTN FRAME",
            nearlyEqual(rotatedProjection.getX(), 4.0) &&
            nearlyEqual(rotatedProjection.getY(), -3.0) &&
            nearlyEqual(rotatedProjection.getZ(), 12.0) &&
            nearlyEqual(rotatedProjection.magnitude(), 13.0)
        );

        // 5. 속도 벡터 각도
        const auto parallel =
            EncounterAnalyzer::calculateAngle(
                Vector3(1.0, 0.0, 0.0),
                Vector3(2.0, 0.0, 0.0)
            );

        const auto perpendicular =
            EncounterAnalyzer::calculateAngle(
                Vector3(1.0, 0.0, 0.0),
                Vector3(0.0, 1.0, 0.0)
            );

        const auto opposite =
            EncounterAnalyzer::calculateAngle(
                Vector3(1.0, 0.0, 0.0),
                Vector3(-1.0, 0.0, 0.0)
            );

        check(
            "ENCOUNTER ANGLES",
            parallel && perpendicular && opposite &&
            nearlyEqual(*parallel, 0.0) &&
            nearlyEqual(*perpendicular, 90.0) &&
            nearlyEqual(*opposite, 180.0)
        );

        // 6. 영벡터의 각도는 정의되지 않음
        check(
            "UNDEFINED ANGLE",
            !EncounterAnalyzer::calculateAngle(
                Vector3(0.0, 0.0, 0.0),
                Vector3(1.0, 0.0, 0.0)
            ).has_value()
        );

        // 7. 잘못된 궤도면 거부
        bool invalidFrameRejected = false;

        try
        {
            auto invalid = primary;

            invalid.velocity =
                Vector3(7.0, 0.0, 0.0);

            EncounterAnalyzer::createRTNFrame(
                invalid
            );
        }
        catch (const std::invalid_argument&)
        {
            invalidFrameRejected = true;
        }

        check(
            "INVALID ORBITAL PLANE",
            invalidFrameRejected
        );

        // 8. 거리 함수의 정밀 진입 및 이탈 시각
        const auto encounter =
            runSynthetic(
                origin,
                7.3,
                3.0,
                5.0
            );

        const auto& interval =
            encounter.interval.value();

        const double entry =
            secondsBetween(
                origin,
                interval.entryTime
            );

        const double exit =
            secondsBetween(
                origin,
                interval.exitTime
            );

        check(
            "ENTRY AND EXIT REFINEMENT",
            nearlyEqual(entry, 5.3, 0.1) &&
            nearlyEqual(exit, 9.3, 0.1) &&
            interval.entryUncertaintySeconds <= 0.1 &&
            interval.exitUncertaintySeconds <= 0.1 &&
            !interval.clippedAtStart &&
            !interval.clippedAtEnd &&
            interval.evaluations > 0
        );

        // 9. 지속 시간 검증
        check(
            "ENCOUNTER DURATION",
            interval.getDurationSeconds() >= 3.8 &&
            interval.getDurationSeconds() <= 4.0 + 1e-8
        );

        // 10. RTN 좌표 변환 후 크기 보존
        check(
            "RTN MAGNITUDE CONSERVATION",
            nearlyEqual(
                encounter.geometry
                    .relativePositionRTN.magnitude(),
                encounter.geometry.motion.distance
            ) &&
            nearlyEqual(
                encounter.geometry
                    .relativeVelocityRTN.magnitude(),
                encounter.geometry.motion.relativeSpeed
            )
        );

        // 11. 기준 거리 밖의 최근접 결과
        const auto outside =
            runSynthetic(
                origin, 7.3, 3.0, 2.0
            );

        check(
            "OUTSIDE SCREENING THRESHOLD",
            !outside.hasEncounterInterval() &&
            !outside.event.isWithinThreshold()
        );

        // 12. 탐색 시작 경계 처리
        const auto clippedStart =
            runSynthetic(
                origin, 1.0, 3.0, 5.0
            );

        check(
            "CLIPPED START",
            clippedStart.interval.has_value() &&
            clippedStart.interval->clippedAtStart &&
            !clippedStart.interval->clippedAtEnd &&
            clippedStart.interval->entryTime == origin &&
            nearlyEqual(
                secondsBetween(
                    origin,
                    clippedStart.interval->exitTime
                ),
                3.0,
                0.1
            )
        );

        // 13. 탐색 종료 경계 처리
        const auto clippedEnd =
            runSynthetic(
                origin, 19.0, 3.0, 5.0
            );

        check(
            "CLIPPED END",
            clippedEnd.interval.has_value() &&
            !clippedEnd.interval->clippedAtStart &&
            clippedEnd.interval->clippedAtEnd &&
            clippedEnd.interval->exitTime ==
                origin + std::chrono::seconds(20) &&
            nearlyEqual(
                secondsBetween(
                    origin,
                    clippedEnd.interval->entryTime
                ),
                17.0,
                0.1
            )
        );

        // 14. 전체 탐색 기간이 기준 거리 이하
        const auto entire =
            runSynthetic(
                origin, 7.3, 3.0, 100.0
            );

        check(
            "ENTIRE INTERVAL WITHIN THRESHOLD",
            entire.interval.has_value() &&
            entire.interval->clippedAtStart &&
            entire.interval->clippedAtEnd &&
            nearlyEqual(
                entire.interval->getDurationSeconds(),
                20.0
            ) &&
            entire.interval->evaluations == 0
        );

        // 15. 미정밀화 결과 거부
        bool unresolvedRejected = false;

        try
        {
            ConjunctionSearchConfig config;
            ConjunctionDetector detector(config);
            EncounterAnalyzer analyzer;

            ClosestApproachRefiner::Evaluator evaluator =
                [&](const TimeUtils::TimePoint& time)
            {
                const auto states =
                    createStates(
                        origin, time, 7.3, 3.0
                    );

                return RelativeMotionCalculator::calculate(
                    states.first,
                    states.second
                );
            };

            const auto scan =
                detector.analyzeSamples({
                    evaluator(origin),
                    evaluator(
                        origin +
                        std::chrono::seconds(10)
                    )
                });

            const auto states =
                createStates(
                    origin, origin, 7.3, 3.0
                );

            const RefinementResult unresolved;

            analyzer.analyze(
                scan,
                unresolved,
                states.first,
                states.second,
                evaluator
            );
        }
        catch (const std::invalid_argument&)
        {
            unresolvedRejected = true;
        }

        check(
            "UNRESOLVED REFINEMENT",
            unresolvedRejected
        );

        std::cout
            << "\nExpected Entry: 5.3 sec\n"
            << "Calculated Entry: "
            << entry << " sec\n"
            << "Expected Exit: 9.3 sec\n"
            << "Calculated Exit: "
            << exit << " sec\n"
            << "Encounter Duration: "
            << interval.getDurationSeconds()
            << " sec\n"
            << "Boundary Evaluations: "
            << interval.evaluations
            << "\n";

        std::cout
            << "\n====================================\n"
            << "       ENCOUNTER ANALYZER SUMMARY\n"
            << "====================================\n"
            << "Passed: "
            << passed << " / " << total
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