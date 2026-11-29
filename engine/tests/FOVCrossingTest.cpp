#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/FOVCrossingRefiner.hpp"
#include "astronomy/SatelliteDirectionCalculator.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include "coordinates/CoordinateTransform.hpp"
#include "observation/Observer.hpp"
#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace orbit;

namespace
{
    using TimePoint = TimeUtils::TimePoint;

    int passedTests = 0;
    int failedTests = 0;

    const TimePoint BASE_TIME =
        TimeUtils::parseISO8601(
            "2026-11-26T12:00:00Z"
        );

    // ====================================
    // 1. 공통 테스트 함수
    // ====================================

    void require(
        bool condition,
        const std::string& message
    )
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void requireNear(
        double actual,
        double expected,
        double tolerance,
        const std::string& message
    )
    {
        if (
            !std::isfinite(actual) ||
            std::abs(actual - expected) > tolerance
        )
        {
            throw std::runtime_error(
                message +
                " | expected=" +
                std::to_string(expected) +
                ", actual=" +
                std::to_string(actual)
            );
        }
    }

    template<typename Function>
    void requireThrows(
        Function function,
        const std::string& message
    )
    {
        bool thrown = false;

        try
        {
            function();
        }
        catch (const std::exception&)
        {
            thrown = true;
        }

        require(thrown, message);
    }

    template<typename Function>
    void runTest(
        const std::string& name,
        Function function
    )
    {
        try
        {
            function();

            ++passedTests;

            std::cout
                << "[PASS] "
                << name
                << '\n';
        }
        catch (const std::exception& exception)
        {
            ++failedTests;

            std::cout
                << "[FAIL] "
                << name
                << '\n'
                << "       "
                << exception.what()
                << '\n';
        }
    }

    // ====================================
    // 2. 합성 시간 및 샘플 생성
    // ====================================

    TimePoint timeAt(double seconds)
    {
        return BASE_TIME +
            std::chrono::duration_cast<
                TimePoint::duration
            >(
                std::chrono::duration<double>(
                    seconds
                )
            );
    }

    double secondsAt(const TimePoint& time)
    {
        return std::chrono::duration<double>(
            time - BASE_TIME
        ).count();
    }

    // 실제 SGP4 전파 없이 탐색 알고리즘만
    // 독립적으로 검증하기 위한 합성 샘플
    //
    // 반경 1도의 원형 FOV를 가정한다.
    FOVCrossingSample makeSample(
        const TimePoint& time,
        double separationDeg,
        const FOVCrossingConfig& config = {},
        double satelliteAltitudeDeg = 45.0,
        double targetAltitudeDeg = 45.0
    )
    {
        FOVCrossingSample sample;

        // 위성 정보
        sample.satelliteDirection.noradId = 99999;

        sample.satelliteDirection.timestamp = time;

        sample.satelliteDirection.rangeKm = 800.0;

        sample.satelliteDirection.horizontal =
            HorizontalCoordinates{
                90.0,
                satelliteAltitudeDeg,
                true
            };

        // 합성 데이터에서는 실제 좌표계
        // 근사 변환을 수행하지 않는다.
        sample.satelliteDirection
            .usedApproximateFrameTransform = false;

        // 천체 정보
        sample.targetVisibility.targetId =
            "SYNTHETIC-TARGET";

        sample.targetVisibility.targetName =
            "Synthetic Target";

        sample.targetVisibility.timestamp = time;

        sample.targetVisibility.horizontal =
            HorizontalCoordinates{
                90.0,
                targetAltitudeDeg,
                true
            };

        sample.targetVisibility.minimumAltitudeDeg =
            config.minimumTargetAltitudeDeg;

        sample.targetVisibility.aboveHorizon =
            targetAltitudeDeg > 0.0;

        sample.targetVisibility.meetsMinimumAltitude =
            targetAltitudeDeg >=
                config.minimumTargetAltitudeDeg;

        sample.minimumSatelliteAltitudeDeg =
            config.minimumSatelliteAltitudeDeg;

        // FOV 판정 정보
        sample.containment.shape =
            FOVShape::Circular;

        sample.containment.angularSeparationDeg =
            separationDeg;

        sample.containment.signedMarginDeg =
            1.0 - separationDeg;

        sample.containment.effectiveToleranceDeg =
            0.0;

        sample.containment.inFront =
            separationDeg < 90.0;

        if (
            !sample.containment.inFront ||
            separationDeg > 1.0
        )
        {
            sample.containment.status =
                FOVContainmentStatus::Outside;
        }
        else if (separationDeg == 1.0)
        {
            sample.containment.status =
                FOVContainmentStatus::Boundary;
        }
        else
        {
            sample.containment.status =
                FOVContainmentStatus::Inside;
        }

        return sample;
    }

    // 중심 시각과 각속도를 이용해
    // 정답을 알고 있는 통과 함수를 생성한다.
    //
    // separation(t) =
    // minimum + rate * abs(t - center)
    FOVCrossingAnalyzer::Evaluator makeCrossing(
        double centerSeconds,
        double rateDegPerSecond,
        double minimumSeparationDeg,
        const FOVCrossingConfig& config = {}
    )
    {
        return [=](const TimePoint& time)
        {
            const double separation =
                minimumSeparationDeg +
                rateDegPerSecond *
                    std::abs(
                        secondsAt(time) -
                        centerSeconds
                    );

            return makeSample(
                time,
                separation,
                config
            );
        };
    }

    // ====================================
    // 3. Configuration 테스트
    // ====================================

    void testDefaultConfig()
    {
        const FOVCrossingConfig config;

        config.validate();

        requireNear(
            config.getEffectiveStepSeconds(),
            1.0,
            1.0e-12,
            "Invalid effective sampling step."
        );

        requireNear(
            config.timeToleranceSeconds,
            0.01,
            1.0e-12,
            "Invalid default time tolerance."
        );
    }

    void testInvalidConfig()
    {
        FOVCrossingConfig config;

        config.stepSeconds = 0.0;

        requireThrows(
            [&]
            {
                config.validate();
            },
            "Zero step must be rejected."
        );

        config = FOVCrossingConfig{};
        config.maxSubstepSeconds = -1.0;

        requireThrows(
            [&]
            {
                config.validate();
            },
            "Negative substep must be rejected."
        );

        config = FOVCrossingConfig{};
        config.timeToleranceSeconds = 1.0;

        requireThrows(
            [&]
            {
                config.validate();
            },
            "Invalid time tolerance must be rejected."
        );

        config = FOVCrossingConfig{};
        config.minimumTargetAltitudeDeg = 91.0;

        requireThrows(
            [&]
            {
                config.validate();
            },
            "Invalid target altitude must be rejected."
        );

        config = FOVCrossingConfig{};
        config.maxEvaluations = 1;

        requireThrows(
            [&]
            {
                config.validate();
            },
            "Invalid evaluation budget must be rejected."
        );
    }

    // ====================================
    // 4. 위성 관측 방향 테스트
    // ====================================

    // 위도 0도, 경도 0도의 관측자
    Observer equatorialObserver()
    {
        return Observer(
            "Equatorial Test Observer",
            GeodeticCoordinate{
                0.0,
                0.0,
                0.0
            }
        );
    }

    // 적도 및 본초자오선에서는
    // ECEF X = Up, Y = East, Z = North
    EarthFixedState makeEarthFixedState(
        const Observer& observer,
        double eastKm,
        double northKm,
        double upKm
    )
    {
        EarthFixedState state;

        state.noradId = 99999;

        state.timestamp = BASE_TIME;

        state.position =
            observer.getECEFPosition() +
            Vector3(
                upKm,
                eastKm,
                northKm
            );

        return state;
    }

    void testZenithDirection()
    {
        const Observer observer =
            equatorialObserver();

        const auto state =
            makeEarthFixedState(
                observer,
                0.0,
                0.0,
                500.0
            );

        const auto direction =
            SatelliteDirectionCalculator::
                calculateFromECEF(
                    state,
                    observer
                );

        requireNear(
            direction.rangeKm,
            500.0,
            1.0e-9,
            "Invalid zenith range."
        );

        requireNear(
            direction.horizontal.altitudeDeg,
            90.0,
            1.0e-9,
            "Invalid zenith altitude."
        );

        require(
            !direction.horizontal.azimuthDefined,
            "Zenith azimuth must be undefined."
        );

        require(
            direction.isAboveHorizon(),
            "Zenith must be above horizon."
        );

        requireNear(
            direction.enuUnitDirection.getZ(),
            1.0,
            1.0e-12,
            "Invalid zenith direction."
        );
    }

    void testCardinalDirections()
    {
        const Observer observer =
            equatorialObserver();

        struct TestCase
        {
            double east;
            double north;
            double azimuth;
        };

        const TestCase cases[] = {
            { 100.0,    0.0,  90.0 },
            {   0.0,  100.0,   0.0 },
            {-100.0,    0.0, 270.0 },
            {   0.0, -100.0, 180.0 }
        };

        for (const auto& test : cases)
        {
            const auto state =
                makeEarthFixedState(
                    observer,
                    test.east,
                    test.north,
                    100.0
                );

            const auto direction =
                SatelliteDirectionCalculator::
                    calculateFromECEF(
                        state,
                        observer
                    );

            requireNear(
                direction.horizontal.azimuthDeg,
                test.azimuth,
                1.0e-9,
                "Invalid cardinal azimuth."
            );

            requireNear(
                direction.horizontal.altitudeDeg,
                45.0,
                1.0e-9,
                "Invalid cardinal altitude."
            );

            requireNear(
                direction.rangeKm,
                std::sqrt(20000.0),
                1.0e-9,
                "Invalid cardinal range."
            );
        }
    }

    void testInvalidDirection()
    {
        const Observer observer =
            equatorialObserver();

        const auto state =
            makeEarthFixedState(
                observer,
                0.0,
                0.0,
                0.0
            );

        requireThrows(
            [&]
            {
                SatelliteDirectionCalculator::
                    calculateFromECEF(
                        state,
                        observer
                    );
            },
            "Zero observation range must be rejected."
        );

        SGP4Propagator propagator;

        requireThrows(
            [&]
            {
                SatelliteDirectionCalculator::
                    calculate(
                        propagator,
                        observer,
                        BASE_TIME
                    );
            },
            "Uninitialized propagator must be rejected."
        );
    }

    void testDirectionRoundTrip()
    {
        const Observer observer =
            equatorialObserver();

        const auto state =
            makeEarthFixedState(
                observer,
                300.0,
                400.0,
                500.0
            );

        const auto direction =
            SatelliteDirectionCalculator::
                calculateFromECEF(
                    state,
                    observer
                );

        requireNear(
            direction.rangeKm,
            std::sqrt(500000.0),
            1.0e-9,
            "Invalid observation range."
        );

        requireNear(
            direction.enuUnitDirection.magnitude(),
            1.0,
            1.0e-12,
            "ENU direction must be normalized."
        );

        requireNear(
            direction.meanOfDateUnitDirection
                .magnitude(),
            1.0,
            1.0e-12,
            "Equatorial direction must be normalized."
        );

        const auto reconstructed =
            CelestialCoordinateTransform::
                equatorialToHorizontalAtLST(
                    direction.meanOfDateCoordinates,
                    observer.getLocation().latitude,
                    direction.sidereal.localMeanDeg
                );

        const double error =
            CelestialCoordinateTransform::
                angularSeparationDeg(
                    reconstructed,
                    direction.horizontal
                );

        requireNear(
            error,
            0.0,
            1.0e-9,
            "Direction round-trip failed."
        );

        std::cout
            << "       Direction round-trip error: "
            << error
            << " deg\n";
    }

    // ====================================
    // 5. Bisection 테스트
    // ====================================

    // 중심 시각: 10초
    // 최소 각거리: 0.2도
    // 각속도: 0.4 deg/s
    //
    // Entry = 8초
    // Exit  = 12초

    void testEntryBoundary()
    {
        const FOVCrossingRefiner refiner;

        const auto evaluator =
            makeCrossing(
                10.0,
                0.4,
                0.2
            );

        const auto result =
            refiner.refineBoundary(
                evaluator(timeAt(7.0)),
                evaluator(timeAt(9.0)),
                FOVBoundaryType::Entry,
                evaluator
            );

        require(
            result.converged,
            "Entry refinement did not converge."
        );

        require(
            result.insideSample.isCrossingCandidate(),
            "Entry inside sample is invalid."
        );

        require(
            !result.outsideSample.isCrossingCandidate(),
            "Entry outside sample is invalid."
        );

        requireNear(
            secondsAt(
                result.insideSample.getTimestamp()
            ),
            8.0,
            0.01,
            "Incorrect entry time."
        );

        require(
            result.finalIntervalSeconds <= 0.01,
            "Entry interval is too large."
        );
    }

    void testExitBoundary()
    {
        const FOVCrossingRefiner refiner;

        const auto evaluator =
            makeCrossing(
                10.0,
                0.4,
                0.2
            );

        const auto result =
            refiner.refineBoundary(
                evaluator(timeAt(11.0)),
                evaluator(timeAt(13.0)),
                FOVBoundaryType::Exit,
                evaluator
            );

        require(
            result.converged,
            "Exit refinement did not converge."
        );

        require(
            result.insideSample.isCrossingCandidate(),
            "Exit inside sample is invalid."
        );

        require(
            !result.outsideSample.isCrossingCandidate(),
            "Exit outside sample is invalid."
        );

        requireNear(
            secondsAt(
                result.insideSample.getTimestamp()
            ),
            12.0,
            0.01,
            "Incorrect exit time."
        );

        require(
            result.finalIntervalSeconds <= 0.01,
            "Exit interval is too large."
        );
    }

    void testInvalidBoundary()
    {
        const FOVCrossingRefiner refiner;

        const auto evaluator =
            makeCrossing(
                10.0,
                0.4,
                0.2
            );

        requireThrows(
            [&]
            {
                refiner.refineBoundary(
                    evaluator(timeAt(9.0)),
                    evaluator(timeAt(10.0)),
                    FOVBoundaryType::Entry,
                    evaluator
                );
            },
            "Inside-inside entry must be rejected."
        );

        requireThrows(
            [&]
            {
                refiner.refineBoundary(
                    evaluator(timeAt(13.0)),
                    evaluator(timeAt(14.0)),
                    FOVBoundaryType::Exit,
                    evaluator
                );
            },
            "Outside-outside exit must be rejected."
        );
    }

    // ====================================
    // 6. Ternary Search 테스트
    // ====================================

    void testClosestApproach()
    {
        const FOVCrossingRefiner refiner;

        const auto evaluator =
            makeCrossing(
                10.37,
                0.4,
                0.2
            );

        const auto coarse =
            evaluator(timeAt(10.0));

        const auto result =
            refiner.refineClosestApproach(
                evaluator(timeAt(9.0)),
                coarse,
                evaluator(timeAt(11.0)),
                evaluator
            );

        require(
            result.converged,
            "Closest approach did not converge."
        );

        requireNear(
            secondsAt(
                result.bestSample.getTimestamp()
            ),
            10.37,
            0.01,
            "Incorrect closest approach time."
        );

        requireNear(
            result.bestSample
                .getAngularSeparationDeg(),
            0.2,
            0.004,
            "Incorrect minimum separation."
        );

        require(
            result.getAngularImprovementDeg() >= 0.0,
            "Refinement made the result worse."
        );

        std::cout
            << "       Closest approach time: "
            << secondsAt(
                result.bestSample.getTimestamp()
            )
            << " s\n"

            << "       Minimum separation: "
            << result.bestSample
                .getAngularSeparationDeg()
            << " deg\n";
    }

    void testNonCandidateRefinement()
    {
        const FOVCrossingRefiner refiner;

        const FOVCrossingRefiner::Evaluator evaluator =
            [](const TimePoint& time)
            {
                const double t = secondsAt(time);

                // t=1 부근에 짧은 이탈 구간 삽입
                const bool outside =
                    t > 0.8 && t < 1.2;

                return makeSample(
                    time,
                    outside ? 2.0 : 0.2
                );
            };

        const auto result =
            refiner.refineClosestApproach(
                evaluator(timeAt(0.0)),
                evaluator(timeAt(1.5)),
                evaluator(timeAt(3.0)),
                evaluator
            );

        require(
            result.encounteredNonCandidate,
            "Internal discontinuity was not detected."
        );

        require(
            !result.converged,
            "Discontinuous search must not converge."
        );
    }

    void testIterationLimit()
    {
        FOVCrossingConfig config;

        config.maxRefinementIterations = 1;

        const FOVCrossingRefiner refiner(config);

        const auto evaluator =
            makeCrossing(
                10.0,
                0.4,
                0.2,
                config
            );

        const auto result =
            refiner.refineBoundary(
                evaluator(timeAt(7.0)),
                evaluator(timeAt(9.0)),
                FOVBoundaryType::Entry,
                evaluator
            );

        require(
            result.iterations == 1,
            "Iteration limit was not respected."
        );

        require(
            !result.converged,
            "Search must not report false convergence."
        );
    }

    void testInvalidEvaluator()
    {
        const FOVCrossingAnalyzer analyzer;

        requireThrows(
            [&]
            {
                analyzer.analyze(
                    timeAt(0.0),
                    timeAt(10.0),
                    "Synthetic Satellite",
                    FOVCrossingAnalyzer::Evaluator{}
                );
            },
            "Empty evaluator must be rejected."
        );

        const FOVCrossingAnalyzer::Evaluator wrongTime =
            [](const TimePoint& time)
            {
                return makeSample(
                    time + std::chrono::seconds(1),
                    0.5
                );
            };

        requireThrows(
            [&]
            {
                analyzer.analyze(
                    timeAt(0.0),
                    timeAt(10.0),
                    "Synthetic Satellite",
                    wrongTime
                );
            },
            "Incorrect timestamp must be rejected."
        );

        const FOVCrossingAnalyzer::Evaluator wrongId =
            [](const TimePoint& time)
            {
                auto sample =
                    makeSample(time, 0.5);

                if (secondsAt(time) > 0.0)
                {
                    sample.satelliteDirection.noradId =
                        99998;
                }

                return sample;
            };

        requireThrows(
            [&]
            {
                analyzer.analyze(
                    timeAt(0.0),
                    timeAt(10.0),
                    "Synthetic Satellite",
                    wrongId
                );
            },
            "Changing satellite identity must be rejected."
        );
    }

    // ====================================
    // 7. Crossing Analyzer 테스트
    // ====================================

    void testSingleCrossing()
    {
        const FOVCrossingAnalyzer analyzer;

        const auto evaluator =
            makeCrossing(
                10.37,
                0.4,
                0.2
            );

        const auto result =
            analyzer.analyze(
                timeAt(0.0),
                timeAt(20.0),
                "Synthetic Satellite",
                evaluator
            );

        require(
            result.getEventCount() == 1,
            "Expected one crossing event."
        );

        const auto& event =
            result.events.front();

        require(
            event.isValid(),
            "Generated event is invalid."
        );

        require(
            event.isComplete(),
            "Event must be complete."
        );

        require(
            event.isFullyRefined(),
            "Event boundaries must be refined."
        );

        requireNear(
            secondsAt(event.getEntryTime()),
            8.37,
            0.01,
            "Incorrect entry."
        );

        requireNear(
            secondsAt(event.getExitTime()),
            12.37,
            0.01,
            "Incorrect exit."
        );

        requireNear(
            event.getDurationSeconds(),
            4.0,
            0.02,
            "Incorrect duration."
        );

        requireNear(
            secondsAt(event.getClosestApproachTime()),
            10.37,
            0.01,
            "Incorrect closest approach."
        );

        require(
            result.samplingEvaluations == 21,
            "Incorrect sampling count."
        );

        require(
            result.refinementEvaluations ==
                event.refinementEvaluations,
            "Incorrect refinement count."
        );

        std::cout
            << "       Entry: "
            << secondsAt(event.getEntryTime())
            << " s\n"

            << "       Exit: "
            << secondsAt(event.getExitTime())
            << " s\n"

            << "       Duration: "
            << event.getDurationSeconds()
            << " s\n";
    }

    void testMultipleCrossings()
    {
        const FOVCrossingAnalyzer analyzer;

        const FOVCrossingAnalyzer::Evaluator evaluator =
            [](const TimePoint& time)
            {
                const double t =
                    secondsAt(time);

                const double first =
                    0.2 +
                    0.4 * std::abs(t - 5.0);

                const double second =
                    0.2 +
                    0.4 * std::abs(t - 15.0);

                return makeSample(
                    time,
                    std::min(first, second)
                );
            };

        const auto result =
            analyzer.analyze(
                timeAt(0.0),
                timeAt(20.0),
                "Synthetic Satellite",
                evaluator
            );

        require(
            result.getEventCount() == 2,
            "Expected two crossing events."
        );

        require(
            result.getCompleteEventCount() == 2,
            "Both events must be complete."
        );

        require(
            result.events[0].getExitTime() <
            result.events[1].getEntryTime(),
            "Crossing events must be ordered."
        );

        requireNear(
            result.getTotalDurationSeconds(),
            8.0,
            0.04,
            "Incorrect total duration."
        );
    }

    void testNoCrossing()
    {
        const FOVCrossingAnalyzer analyzer;

        const auto result =
            analyzer.analyze(
                timeAt(0.0),
                timeAt(10.0),
                "Synthetic Satellite",

                [](const TimePoint& time)
                {
                    return makeSample(
                        time,
                        3.0
                    );
                }
            );

        require(
            !result.hasEvents(),
            "No crossing should be detected."
        );

        require(
            result.candidateSamples == 0,
            "Unexpected candidate sample."
        );

        require(
            result.refinementEvaluations == 0,
            "Unexpected refinement."
        );
    }

    void testShortCrossing()
    {
        // 실제 통과 시간: 5.0 ~ 5.5초
        FOVCrossingConfig coarseConfig;

        coarseConfig.stepSeconds = 10.0;
        coarseConfig.maxSubstepSeconds = 10.0;

        FOVCrossingConfig fineConfig;

        fineConfig.stepSeconds = 10.0;
        fineConfig.maxSubstepSeconds = 0.1;

        fineConfig.timeToleranceSeconds = 0.001;

        const FOVCrossingAnalyzer coarseAnalyzer(
            coarseConfig
        );

        const FOVCrossingAnalyzer fineAnalyzer(
            fineConfig
        );

        const auto coarse =
            coarseAnalyzer.analyze(
                timeAt(0.0),
                timeAt(10.0),
                "Synthetic Satellite",
                makeCrossing(
                    5.25,
                    4.0,
                    0.0,
                    coarseConfig
                )
            );

        const auto fine =
            fineAnalyzer.analyze(
                timeAt(0.0),
                timeAt(10.0),
                "Synthetic Satellite",
                makeCrossing(
                    5.25,
                    4.0,
                    0.0,
                    fineConfig
                )
            );

        // 긴 간격에서는 통과를 놓칠 수 있다.
        require(
            coarse.getEventCount() == 0,
            "Coarse sampling should miss this event."
        );

        // 짧은 간격에서는 통과를 검출해야 한다.
        require(
            fine.getEventCount() == 1,
            "Fine sampling failed to detect event."
        );

        requireNear(
            fine.events.front().getDurationSeconds(),
            0.5,
            0.002,
            "Incorrect short crossing duration."
        );

        std::cout
            << "       Coarse events: "
            << coarse.getEventCount()
            << '\n'

            << "       Fine events: "
            << fine.getEventCount()
            << '\n'

            << "       Fine duration: "
            << fine.events.front().getDurationSeconds()
            << " s\n";
    }

    void testClippedEvents()
    {
        const FOVCrossingAnalyzer analyzer;

        // 원래 통과 범위는 8~12초
        const auto evaluator =
            makeCrossing(
                10.0,
                0.4,
                0.2
            );

        const auto entryClipped =
            analyzer.analyze(
                timeAt(9.0),
                timeAt(15.0),
                "Synthetic Satellite",
                evaluator
            );

        require(
            entryClipped.getEventCount() == 1,
            "Missing entry-clipped event."
        );

        require(
            entryClipped.events.front().entryClipped &&
            !entryClipped.events.front().exitClipped,
            "Incorrect entry clipping."
        );

        const auto exitClipped =
            analyzer.analyze(
                timeAt(5.0),
                timeAt(11.0),
                "Synthetic Satellite",
                evaluator
            );

        require(
            exitClipped.getEventCount() == 1,
            "Missing exit-clipped event."
        );

        require(
            !exitClipped.events.front().entryClipped &&
            exitClipped.events.front().exitClipped,
            "Incorrect exit clipping."
        );

        const auto bothClipped =
            analyzer.analyze(
                timeAt(9.0),
                timeAt(11.0),
                "Synthetic Satellite",
                evaluator
            );

        require(
            bothClipped.getEventCount() == 1,
            "Missing fully clipped event."
        );

        require(
            bothClipped.events.front().entryClipped &&
            bothClipped.events.front().exitClipped,
            "Incorrect double clipping."
        );

        requireNear(
            bothClipped.events.front()
                .getDurationSeconds(),
            2.0,
            1.0e-9,
            "Incorrect clipped duration."
        );
    }

    void testAltitudeConstraints()
    {
        FOVCrossingConfig config;

        config.minimumSatelliteAltitudeDeg = 10.0;

        config.minimumTargetAltitudeDeg = 20.0;

        const auto time = timeAt(0.0);

        require(
            makeSample(
                time,
                0.5,
                config,
                30.0,
                40.0
            ).isCrossingCandidate(),
            "Valid observation was excluded."
        );

        require(
            !makeSample(
                time,
                0.5,
                config,
                5.0,
                40.0
            ).isCrossingCandidate(),
            "Satellite altitude constraint failed."
        );

        require(
            !makeSample(
                time,
                0.5,
                config,
                30.0,
                10.0
            ).isCrossingCandidate(),
            "Target altitude constraint failed."
        );

        require(
            !makeSample(
                time,
                0.5,
                config,
                -1.0,
                40.0
            ).isCrossingCandidate(),
            "Below-horizon satellite was included."
        );
    }

    void testSamplingEndpoint()
    {
        const FOVCrossingAnalyzer analyzer;

        const auto result =
            analyzer.analyze(
                timeAt(0.0),
                timeAt(3.5),
                "Synthetic Satellite",

                [](const TimePoint& time)
                {
                    return makeSample(
                        time,
                        3.0
                    );
                }
            );

        // 0, 1, 2, 3, 3.5초
        require(
            result.samplingEvaluations == 5,
            "Final endpoint was not sampled."
        );

        requireNear(
            result.maximumSampleGapSeconds,
            1.0,
            1.0e-9,
            "Incorrect maximum sample gap."
        );
    }

    void testEvaluationBudget()
    {
        FOVCrossingConfig config;

        config.maxEvaluations = 5;

        const FOVCrossingAnalyzer analyzer(
            config
        );

        requireThrows(
            [&]
            {
                analyzer.analyze(
                    timeAt(0.0),
                    timeAt(10.0),
                    "Synthetic Satellite",

                    [&](const TimePoint& time)
                    {
                        return makeSample(
                            time,
                            3.0,
                            config
                        );
                    }
                );
            },
            "Evaluation budget was not enforced."
        );
    }

    void testDiscontinuousEvent()
    {
        FOVCrossingConfig config;

        config.stepSeconds = 2.0;
        config.maxSubstepSeconds = 2.0;

        const FOVCrossingAnalyzer analyzer(
            config
        );

        const auto result =
            analyzer.analyze(
                timeAt(0.0),
                timeAt(6.0),
                "Synthetic Satellite",

                [&](const TimePoint& time)
                {
                    const double t =
                        secondsAt(time);

                    // 기본 샘플 사이에 짧은
                    // Outside 구간을 삽입한다.
                    const bool outside =
                        t > 0.5 && t < 0.8;

                    return makeSample(
                        time,
                        outside ? 2.0 : 0.2,
                        config
                    );
                }
            );

        require(
            result.getEventCount() == 1,
            "Unexpected event count."
        );

        require(
            result.hasDetectedDiscontinuity(),
            "Discontinuous event warning is missing."
        );

        require(
            result.hasRefinementWarnings(),
            "Refinement warning is missing."
        );

        require(
            !result.events.front()
                .closestApproachRefined,
            "Invalid closest approach convergence."
        );
    }

    // ====================================
    // 8. 실제 ISS OMM 연동 테스트
    // ====================================

    void testISSCrossingIntegration()
    {
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        require(
            !records.empty(),
            "ISS OMM file is empty."
        );

        SGP4Propagator propagator;

        propagator.initialize(
            records.front()
        );

        const auto epoch =
            propagator.getEpoch();

        const SatelliteState state =
            propagator.propagate(epoch);

        require(
            state.noradId == 25544,
            "Expected ISS NORAD ID 25544."
        );

        const EarthFixedState earthFixed =
            CoordinateTransform::temeToECEF(
                state
            );

        // Epoch 시점의 위성 지상 직하점을
        // 테스트 관측자 위치로 사용한다.
        auto location =
            CoordinateTransform::ecefToGeodetic(
                earthFixed.position
            );

        // 지표면 높이 0km로 설정
        location.altitude = 0.0;

        const Observer observer(
            "ISS Subpoint Test Observer",
            location
        );

        const auto direction =
            SatelliteDirectionCalculator::
                calculate(
                    propagator,
                    observer,
                    epoch
                );

        require(
            direction.noradId == 25544,
            "Incorrect ISS direction identity."
        );

        require(
            direction.rangeKm > 0.0,
            "Invalid ISS range."
        );

        requireNear(
            direction.horizontal.altitudeDeg,
            90.0,
            1.0e-6,
            "ISS subpoint altitude mismatch."
        );

        require(
            direction.usedApproximateFrameTransform,
            "Approximation flag is missing."
        );

        // 위성의 해당 시점 방향에 가까운
        // 합성 천체를 생성한다.
        //
        // MOD 방향을 J2000 카탈로그 좌표로
        // 근사 입력하므로 세차 차이가 존재한다.
        // 이를 고려해 전체 지름 10도 FOV를 사용한다.
        const AstronomicalTarget target(
            "ISS-TEST-TARGET",
            "Synthetic ISS Alignment Target",
            TargetType::Other,
            TargetReferenceFrame::J2000Mean,
            direction.meanOfDateCoordinates
        );

        FOVCrossingConfig config;

        config.maxSubstepSeconds = 0.25;

        const FOVCrossingAnalyzer analyzer(
            config
        );

        const FieldOfView fieldOfView =
            FieldOfView::circular(10.0);

        const auto epochSample =
            analyzer.evaluate(
                propagator,
                observer,
                target,
                fieldOfView,
                epoch
            );

        require(
            epochSample.isCrossingCandidate(),
            "ISS alignment candidate was not detected."
        );

        const auto result =
            analyzer.analyze(
                propagator,
                observer,
                target,
                fieldOfView,
                "ISS",
                epoch - std::chrono::seconds(30),
                epoch + std::chrono::seconds(30)
            );

        require(
            result.hasEvents(),
            "No ISS crossing event detected."
        );

        bool containsEpoch = false;

        for (const auto& event : result.events)
        {
            require(
                event.isValid(),
                "Invalid ISS crossing event."
            );

            if (
                event.getEntryTime() <= epoch &&
                epoch <= event.getExitTime()
            )
            {
                containsEpoch = true;
            }
        }

        require(
            containsEpoch,
            "ISS epoch is missing from crossing events."
        );

        std::cout
            << "       ISS range: "
            << direction.rangeKm
            << " km\n"

            << "       ISS altitude: "
            << direction.horizontal.altitudeDeg
            << " deg\n"

            << "       ISS crossing events: "
            << result.getEventCount()
            << '\n'

            << "       ISS crossing duration: "
            << result.getTotalDurationSeconds()
            << " s\n"

            << "       ISS evaluations: "
            << result.getTotalEvaluations()
            << '\n';
    }

    // ====================================
    // 9. 실제 TLE 연동 테스트
    // ====================================

    void testTLEIntegration()
    {
        const auto records =
            TLEParser::loadFromFile(
                "data/samples/noaa14.tle"
            );

        require(
            !records.empty(),
            "NOAA-14 TLE file is empty."
        );

        SGP4Propagator propagator;

        propagator.initialize(
            records.front()
        );

        const Observer observer(
            "Test Observer",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.0
            }
        );

        const auto direction =
            SatelliteDirectionCalculator::
                calculate(
                    propagator,
                    observer,
                    propagator.getEpoch()
                );

        require(
            direction.noradId > 0,
            "Invalid TLE satellite identity."
        );

        require(
            std::isfinite(direction.rangeKm) &&
            direction.rangeKm > 0.0,
            "Invalid TLE observation range."
        );

        requireNear(
            direction.meanOfDateUnitDirection
                .magnitude(),
            1.0,
            1.0e-12,
            "TLE direction normalization failed."
        );

        std::cout
            << "       TLE NORAD ID: "
            << direction.noradId
            << '\n'

            << "       TLE range: "
            << direction.rangeKm
            << " km\n";
    }
}

// ====================================
// 10. Main
// ====================================

int main()
{
    std::cout
        << std::setprecision(12)

        << "====================================\n"
        << "ORBIT-Lab FOV Crossing Verification\n"
        << "====================================\n\n";

    runTest(
        "Default crossing configuration",
        testDefaultConfig
    );

    runTest(
        "Invalid configuration rejection",
        testInvalidConfig
    );

    runTest(
        "Zenith satellite direction",
        testZenithDirection
    );

    runTest(
        "Cardinal satellite directions",
        testCardinalDirections
    );

    runTest(
        "Invalid direction rejection",
        testInvalidDirection
    );

    runTest(
        "Direction round-trip",
        testDirectionRoundTrip
    );

    runTest(
        "Entry boundary refinement",
        testEntryBoundary
    );

    runTest(
        "Exit boundary refinement",
        testExitBoundary
    );

    runTest(
        "Invalid boundary rejection",
        testInvalidBoundary
    );

    runTest(
        "Closest approach refinement",
        testClosestApproach
    );

    runTest(
        "Non-candidate refinement detection",
        testNonCandidateRefinement
    );

    runTest(
        "Refinement iteration limit",
        testIterationLimit
    );

    runTest(
        "Invalid evaluator rejection",
        testInvalidEvaluator
    );

    runTest(
        "Single crossing event",
        testSingleCrossing
    );

    runTest(
        "Multiple crossing events",
        testMultipleCrossings
    );

    runTest(
        "No crossing event",
        testNoCrossing
    );

    runTest(
        "Short crossing detection",
        testShortCrossing
    );

    runTest(
        "Clipped crossing events",
        testClippedEvents
    );

    runTest(
        "Altitude constraints",
        testAltitudeConstraints
    );

    runTest(
        "Sampling endpoint",
        testSamplingEndpoint
    );

    runTest(
        "Evaluation budget",
        testEvaluationBudget
    );

    runTest(
        "Discontinuous event warning",
        testDiscontinuousEvent
    );

    runTest(
        "ISS OMM crossing integration",
        testISSCrossingIntegration
    );

    runTest(
        "NOAA-14 TLE integration",
        testTLEIntegration
    );

    std::cout
        << "\n====================================\n"

        << "Total tests : "
        << passedTests + failedTests
        << '\n'

        << "Passed      : "
        << passedTests
        << '\n'

        << "Failed      : "
        << failedTests
        << '\n'

        << "Result      : "
        << (failedTests == 0 ? "PASS" : "FAIL")

        << "\n====================================\n";

    return failedTests == 0 ? 0 : 1;
}