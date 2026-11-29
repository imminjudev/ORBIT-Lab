#include "astronomy/ExposureInterval.hpp"
#include "astronomy/ObservationSession.hpp"
#include "astronomy/InterferenceInterval.hpp"
#include "astronomy/InterferenceIntervalMerger.hpp"
#include "astronomy/ExposureInterferenceResult.hpp"
#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/TargetCatalogParser.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace orbit;

namespace
{
    using TimePoint = TimeUtils::TimePoint;
    using Span = InterferenceTimeSpan;
    using Merger = InterferenceIntervalMerger;

    int passedTests = 0;
    int failedTests = 0;

    const TimePoint BASE_TIME =
        TimeUtils::parseISO8601("2026-11-26T12:00:00Z");

    // ====================================
    // 1. 공통 테스트 함수
    // ====================================

    void require(bool condition, const std::string& message)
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
                " | expected=" + std::to_string(expected) +
                ", actual=" + std::to_string(actual)
            );
        }
    }

    template<typename Exception, typename Function>
    void requireThrows(
        Function function,
        const std::string& message
    )
    {
        try
        {
            function();
        }
        catch (const Exception&)
        {
            return;
        }

        throw std::runtime_error(message);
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
            std::cout << "[PASS] " << name << '\n';
        }
        catch (const std::exception& exception)
        {
            ++failedTests;

            std::cout
                << "[FAIL] " << name << '\n'
                << "       " << exception.what() << '\n';
        }
    }

    // ====================================
    // 2. 합성 데이터 생성
    // ====================================

    TimePoint timeAt(double seconds)
    {
        return BASE_TIME +
            std::chrono::duration_cast<TimePoint::duration>(
                std::chrono::duration<double>(seconds)
            );
    }

    double secondsAt(const TimePoint& time)
    {
        return std::chrono::duration<double>(
            time - BASE_TIME
        ).count();
    }

    Span makeSpan(double start, double end)
    {
        return Span{timeAt(start), timeAt(end)};
    }

    ExposureInterval makeExposure(
        double start = 0.0,
        double end = 60.0,
        const std::string& id = "EXP-1",
        const std::string& targetId = "M31"
    )
    {
        return ExposureInterval(
            id,
            targetId,
            timeAt(start),
            timeAt(end)
        );
    }

    // 실제 궤도 전파 없이 노출 중첩 알고리즘을
    // 검증하기 위한 합성 FOV 샘플
    FOVCrossingSample makeSample(
        const TimePoint& time,
        int noradId,
        const std::string& targetId,
        double separationDeg = 0.5
    )
    {
        FOVCrossingSample sample;

        sample.satelliteDirection.noradId = noradId;
        sample.satelliteDirection.timestamp = time;
        sample.satelliteDirection.rangeKm = 500.0;

        sample.satelliteDirection.horizontal =
            HorizontalCoordinates{90.0, 45.0, true};

        sample.satelliteDirection
            .usedApproximateFrameTransform = false;

        sample.targetVisibility.targetId = targetId;
        sample.targetVisibility.targetName = targetId;
        sample.targetVisibility.timestamp = time;

        sample.targetVisibility.horizontal =
            HorizontalCoordinates{90.0, 45.0, true};

        sample.targetVisibility.minimumAltitudeDeg = 20.0;
        sample.targetVisibility.aboveHorizon = true;
        sample.targetVisibility.meetsMinimumAltitude = true;

        sample.minimumSatelliteAltitudeDeg = 0.0;

        sample.containment.shape = FOVShape::Circular;
        sample.containment.angularSeparationDeg = separationDeg;
        sample.containment.signedMarginDeg = 1.0 - separationDeg;
        sample.containment.effectiveToleranceDeg = 0.0;
        sample.containment.inFront = separationDeg < 90.0;

        if (separationDeg > 1.0)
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

    // 정답이 알려진 통과 이벤트를 직접 구성한다.
    FOVCrossingEvent makeEvent(
        int noradId,
        const std::string& satelliteName,
        const std::string& targetId,
        double entrySeconds,
        double exitSeconds
    )
    {
        FOVCrossingEvent event;

        event.noradId = noradId;
        event.satelliteName = satelliteName;
        event.targetId = targetId;
        event.targetName = targetId;

        event.entry = makeSample(
            timeAt(entrySeconds),
            noradId,
            targetId
        );

        event.exit = makeSample(
            timeAt(exitSeconds),
            noradId,
            targetId
        );

        event.closestApproach = makeSample(
            timeAt(
                entrySeconds +
                (exitSeconds - entrySeconds) / 2.0
            ),
            noradId,
            targetId,
            0.1
        );

        event.sampleCount = 1;
        event.entryRefined = true;
        event.exitRefined = true;
        event.closestApproachRefined = true;

        event.entryBoundaryWidthSeconds = 0.005;
        event.exitBoundaryWidthSeconds = 0.005;

        event.usedApproximateFrameTransform = false;

        return event;
    }

    // 노출 분석에 사용할 합성 원본 분석 결과
    FOVCrossingAnalysisResult makeAnalysis(
        int noradId,
        double start,
        double end,
        std::initializer_list<std::pair<double, double>> crossings,
        const std::string& targetId = "M31"
    )
    {
        FOVCrossingAnalysisResult analysis;

        analysis.noradId = noradId;
        analysis.satelliteName =
            "SAT-" + std::to_string(noradId);

        analysis.targetId = targetId;
        analysis.targetName = targetId;

        analysis.startTime = timeAt(start);
        analysis.endTime = timeAt(end);

        // 합성 검증용 샘플링 통계
        analysis.samplingEvaluations =
            static_cast<std::size_t>(
                std::ceil(end - start)
            ) + 1;

        analysis.maximumSampleGapSeconds =
            std::min(1.0, end - start);

        analysis.usedApproximateFrameTransform = false;

        for (const auto& crossing : crossings)
        {
            auto event = makeEvent(
                noradId,
                analysis.satelliteName,
                targetId,
                crossing.first,
                crossing.second
            );

            if (event.getEntryTime() == analysis.startTime)
            {
                event.entryClipped = true;
                event.entryRefined = false;
                event.entryBoundaryWidthSeconds.reset();
            }

            if (event.getExitTime() == analysis.endTime)
            {
                event.exitClipped = true;
                event.exitRefined = false;
                event.exitBoundaryWidthSeconds.reset();
            }

            analysis.candidateSamples += event.sampleCount;
            analysis.events.push_back(std::move(event));
        }

        return analysis;
    }

    // ====================================
    // 3. ExposureInterval 테스트
    // ====================================

    void testExposureDuration()
    {
        const auto exposure = makeExposure();

        require(exposure.getId() == "EXP-1",
            "Incorrect exposure ID.");

        require(exposure.getTargetId() == "M31",
            "Incorrect target ID.");

        requireNear(exposure.getDurationSeconds(),
            60.0, 1.0e-9, "Incorrect duration.");

        requireNear(exposure.getDurationMinutes(),
            1.0, 1.0e-9, "Incorrect duration in minutes.");
    }

    void testHalfOpenInterval()
    {
        const auto exposure = makeExposure();

        require(exposure.contains(timeAt(0.0)),
            "Start must be included.");

        require(exposure.contains(timeAt(59.5)),
            "Interior must be included.");

        require(!exposure.contains(timeAt(60.0)),
            "End must be excluded.");

        require(!exposure.contains(timeAt(-1.0)),
            "Earlier time must be excluded.");
    }

    void testExposureOverlap()
    {
        const auto exposure = makeExposure();

        requireNear(
            exposure.getOverlapDurationSeconds(
                timeAt(30.0), timeAt(80.0)
            ),
            30.0, 1.0e-9, "Partial overlap failed."
        );

        requireNear(
            exposure.getOverlapDurationSeconds(
                timeAt(-10.0), timeAt(80.0)
            ),
            60.0, 1.0e-9, "Full coverage failed."
        );

        requireNear(
            exposure.getOverlapRatio(
                timeAt(10.0), timeAt(40.0)
            ),
            0.5, 1.0e-9, "Incorrect overlap ratio."
        );

        requireNear(
            exposure.getOverlapDurationSeconds(
                makeExposure(20.0, 40.0, "EXP-2")
            ),
            20.0, 1.0e-9, "Exposure overlap failed."
        );
    }

    void testZeroOverlap()
    {
        const auto exposure = makeExposure();

        require(!exposure.overlaps(timeAt(60), timeAt(80)),
            "Adjacent interval must not overlap.");

        require(!exposure.overlaps(timeAt(70), timeAt(80)),
            "Disjoint interval must not overlap.");

        require(!exposure.overlaps(timeAt(30), timeAt(30)),
            "Zero-duration interval must not overlap.");

        requireNear(
            exposure.getOverlapDurationSeconds(
                timeAt(60), timeAt(80)
            ),
            0.0, 1.0e-9, "Incorrect zero overlap."
        );
    }

    void testInvalidExposure()
    {
        requireThrows<std::invalid_argument>(
            [] { makeExposure(10, 10); },
            "Zero exposure duration must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [] { makeExposure(20, 10); },
            "Reversed exposure must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [] { makeExposure(0, 60, " "); },
            "Blank exposure ID must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [] { makeExposure(0, 60, "EXP-1", ""); },
            "Empty target ID must be rejected."
        );

        requireThrows<std::invalid_argument>(
            []
            {
                makeExposure().overlaps(
                    timeAt(40), timeAt(20)
                );
            },
            "Reversed overlap interval must be rejected."
        );
    }

    // ====================================
    // 4. ObservationSession 테스트
    // ====================================

    void testEmptySession()
    {
        const ObservationSession session("S1", "Test Session");

        require(session.empty(), "Session must be empty.");

        requireNear(session.getDurationSeconds(),
            0.0, 1.0e-9, "Empty session duration failed.");

        requireNear(session.getDutyCycle(),
            0.0, 1.0e-9, "Empty duty cycle failed.");

        requireThrows<std::logic_error>(
            [&] { session.getStartTime(); },
            "Empty session must have no start time."
        );

        requireThrows<std::logic_error>(
            [&] { session.getEndTime(); },
            "Empty session must have no end time."
        );
    }

    void testRepeatedExposures()
    {
        ObservationSession session("S1", "Repeated Exposures");

        session.addRepeatedExposures(
            "EXP", "M31", timeAt(0), 60.0, 10.0, 4
        );

        require(session.size() == 4,
            "Incorrect exposure count.");

        requireNear(session.getTotalExposureSeconds(),
            240.0, 1.0e-9, "Incorrect total exposure.");

        requireNear(session.getIdleDurationSeconds(),
            30.0, 1.0e-9, "Incorrect idle duration.");

        requireNear(session.getDurationSeconds(),
            270.0, 1.0e-9, "Incorrect session duration.");

        requireNear(session.getDutyCycle(),
            240.0 / 270.0, 1.0e-9, "Incorrect duty cycle.");

        requireNear(
            secondsAt(session.getExposure("EXP-4").getStartTime()),
            210.0, 1.0e-9, "Incorrect final exposure start."
        );

        std::cout
            << "       Session duration: "
            << session.getDurationSeconds() << " s\n"
            << "       Exposure duration: "
            << session.getTotalExposureSeconds() << " s\n"
            << "       Duty cycle: "
            << session.getDutyCycle() * 100.0 << "%\n";
    }

    void testExposureOrdering()
    {
        ObservationSession session("S1", "Ordering");

        session.addExposure(makeExposure(60, 90, "EXP-3"));
        session.addExposure(makeExposure(0, 30, "EXP-1"));
        session.addExposure(makeExposure(30, 60, "EXP-2"));

        const auto& exposures = session.getExposures();

        require(exposures[0].getId() == "EXP-1",
            "First exposure order failed.");

        require(exposures[1].getId() == "EXP-2",
            "Second exposure order failed.");

        require(exposures[2].getId() == "EXP-3",
            "Third exposure order failed.");

        requireNear(session.getDutyCycle(),
            1.0, 1.0e-9, "Continuous session duty cycle failed.");
    }

    void testDuplicateExposure()
    {
        ObservationSession session("S1", "Duplicates");

        session.addExposure(makeExposure(0, 30, "EXP-1"));

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addExposure(
                    makeExposure(40, 60, "EXP-1")
                );
            },
            "Duplicate exposure ID must be rejected."
        );

        require(session.size() == 1,
            "Invalid addition changed session.");
    }

    void testOverlappingExposure()
    {
        ObservationSession session("S1", "Overlap");

        session.addExposure(makeExposure(10, 30, "EXP-1"));

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addExposure(
                    makeExposure(20, 40, "EXP-2")
                );
            },
            "Overlapping exposure must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addExposure(
                    makeExposure(0, 20, "EXP-3")
                );
            },
            "Overlap with next exposure must be rejected."
        );

        require(session.size() == 1,
            "Overlapping addition changed session.");
    }

    void testRepeatedExposureRollback()
    {
        ObservationSession session("S1", "Rollback");

        session.addExposure(
            makeExposure(100, 120, "EXISTING")
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addRepeatedExposures(
                    "NEW", "M31", timeAt(0), 30.0, 10.0, 4
                );
            },
            "Overlapping repeated schedule must be rejected."
        );

        require(session.size() == 1,
            "Failed batch changed original session.");

        require(session.containsExposure("EXISTING"),
            "Original exposure was lost.");
    }

    void testInvalidRepeatedSchedule()
    {
        ObservationSession session("S1", "Invalid Schedule");

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addRepeatedExposures(
                    "EXP", "M31", timeAt(0), 0.0, 10.0, 4
                );
            },
            "Zero exposure duration must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addRepeatedExposures(
                    "EXP", "M31", timeAt(0), 60.0, -1.0, 4
                );
            },
            "Negative gap must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                session.addRepeatedExposures(
                    "EXP", "M31", timeAt(0), 60.0, 0.0, 0
                );
            },
            "Zero exposure count must be rejected."
        );

        requireThrows<std::length_error>(
            [&]
            {
                session.addRepeatedExposures(
                    "EXP", "M31", timeAt(0), 60.0, 0.0,
                    ObservationSession::MAX_EXPOSURES + 1
                );
            },
            "Exposure count limit must be enforced."
        );

        requireThrows<std::overflow_error>(
            [&]
            {
                session.addRepeatedExposures(
                    "EXP", "M31", TimePoint::max(),
                    60.0, 0.0, 1
                );
            },
            "Time overflow must be rejected."
        );

        require(session.empty(),
            "Invalid schedule changed session.");
    }

    void testTargetFilteringAndRemoval()
    {
        ObservationSession session("S1", "Multiple Targets");

        session.addExposure(makeExposure(0, 30, "EXP-1", "M31"));
        session.addExposure(makeExposure(30, 60, "EXP-2", "M42"));
        session.addExposure(makeExposure(60, 90, "EXP-3", "M31"));

        require(session.getExposuresForTarget("M31").size() == 2,
            "Target filtering failed.");

        requireNear(
            session.getTargetExposureSeconds("M31"),
            60.0, 1.0e-9, "Incorrect target exposure duration."
        );

        require(session.removeExposure("EXP-2"),
            "Exposure removal failed.");

        require(!session.containsExposure("EXP-2"),
            "Removed exposure still exists.");

        requireNear(session.getIdleDurationSeconds(),
            30.0, 1.0e-9, "Incorrect idle time after removal.");

        require(!session.removeExposure("UNKNOWN"),
            "Unknown exposure removal must return false.");

        session.clear();

        require(session.empty(), "Session clear failed.");
    }

    // ====================================
    // 5. Interval Merger 테스트
    // ====================================

    void testOverlappingMerge()
    {
        const std::vector<Span> intervals{
            makeSpan(24, 40),
            makeSpan(10, 30)
        };

        const auto merged = Merger::merge(intervals);

        require(merged.size() == 1,
            "Overlapping intervals must merge.");

        require(Merger::isMerged(merged),
            "Invalid merged result.");

        requireNear(merged.front().getDurationSeconds(),
            30.0, 1.0e-9, "Incorrect merged duration.");

        requireNear(
            Merger::calculateTotalDurationSeconds(intervals),
            36.0, 1.0e-9, "Incorrect raw duration."
        );
    }

    void testAdjacentMerge()
    {
        const std::vector<Span> intervals{
            makeSpan(0, 10),
            makeSpan(10, 20),
            makeSpan(20, 30)
        };

        const auto merged = Merger::merge(intervals);

        require(merged.size() == 1,
            "Adjacent intervals must merge.");

        requireNear(merged.front().getDurationSeconds(),
            30.0, 1.0e-9, "Incorrect adjacent merge duration.");
    }

    void testNestedAndDuplicateMerge()
    {
        const std::vector<Span> intervals{
            makeSpan(0, 30),
            makeSpan(5, 10),
            makeSpan(0, 30),
            makeSpan(10, 20)
        };

        const auto merged = Merger::merge(intervals);

        require(merged.size() == 1,
            "Nested or duplicate merge failed.");

        requireNear(merged.front().getDurationSeconds(),
            30.0, 1.0e-9, "Nested merge duration failed.");
    }

    void testDisjointMerge()
    {
        const std::vector<Span> intervals{
            makeSpan(40, 50),
            makeSpan(0, 10),
            makeSpan(20, 30)
        };

        const auto merged = Merger::merge(intervals);

        require(merged.size() == 3,
            "Disjoint intervals must remain separate.");

        require(Merger::isMerged(merged),
            "Disjoint intervals are not ordered.");

        requireNear(
            Merger::calculateMergedDurationSeconds(intervals),
            30.0, 1.0e-9, "Incorrect disjoint duration."
        );
    }

    void testClipAndComplement()
    {
        const auto exposure = makeExposure();

        const std::vector<Span> intervals{
            makeSpan(-10, 10),
            makeSpan(20, 30),
            makeSpan(50, 80)
        };

        const auto clipped =
            Merger::clipToExposure(exposure, intervals);

        requireNear(
            Merger::calculateMergedDurationSeconds(clipped),
            30.0, 1.0e-9, "Incorrect clipped duration."
        );

        const auto remaining =
            Merger::findUnobstructedIntervals(exposure, intervals);

        require(remaining.size() == 2,
            "Incorrect complement interval count.");

        require(remaining[0].startTime == timeAt(10),
            "Incorrect first complement start.");

        require(remaining[0].endTime == timeAt(20),
            "Incorrect first complement end.");

        require(remaining[1].startTime == timeAt(30),
            "Incorrect second complement start.");

        require(remaining[1].endTime == timeAt(50),
            "Incorrect second complement end.");

        requireNear(
            Merger::calculateTotalDurationSeconds(remaining),
            30.0, 1.0e-9, "Incorrect complement duration."
        );
    }

    void testInvalidMerge()
    {
        const std::vector<Span> intervals{
            makeSpan(10, 5)
        };

        requireThrows<std::invalid_argument>(
            [&] { Merger::merge(intervals); },
            "Reversed span must be rejected."
        );

        require(!Merger::isMerged(intervals),
            "Invalid interval marked as merged.");

        const std::vector<Span> adjacent{
            makeSpan(0, 10),
            makeSpan(10, 20)
        };

        require(!Merger::isMerged(adjacent),
            "Unmerged adjacent intervals were accepted.");

        const std::vector<Span> empty;

        require(Merger::merge(empty).empty(),
            "Empty merge failed.");

        require(Merger::isMerged(empty),
            "Empty merged result must be valid.");
    }

    // ====================================
    // 6. Exposure Interference 테스트
    // ====================================

    void testSingleInterference()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {makeAnalysis(10001, -10, 100, {{10, 30}})},
            {10001}
        );

        require(result.hasCompleteCoverage(),
            "Complete coverage was not recognized.");

        require(result.getInterferenceCount() == 1,
            "Expected one interference interval.");

        requireNear(result.getMergedOverlapSeconds(),
            20.0, 1.0e-9, "Incorrect interference duration.");

        requireNear(result.getInterferenceRatio(),
            20.0 / 60.0, 1.0e-9, "Incorrect interference ratio.");

        require(!result.hasQualityWarnings(),
            "Unexpected quality warning.");
    }

    void testMultipleSatelliteInterference()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {
                makeAnalysis(10001, -10, 100, {{10, 30}}),
                makeAnalysis(10002, -10, 100, {{24, 40}})
            },
            {10001, 10002}
        );

        require(result.getInterferenceCount() == 2,
            "Expected two satellite intervals.");

        require(result.getInterferingSatelliteCount() == 2,
            "Incorrect interfering satellite count.");

        require(result.getMergedIntervalCount() == 1,
            "Expected one merged interval.");

        requireNear(result.getRawOverlapSeconds(),
            36.0, 1.0e-9, "Incorrect raw overlap.");

        requireNear(result.getMergedOverlapSeconds(),
            30.0, 1.0e-9, "Incorrect merged overlap.");

        requireNear(result.getDuplicateOverlapSeconds(),
            6.0, 1.0e-9, "Incorrect duplicate overlap.");

        requireNear(result.getNoDetectedInterferenceSeconds(),
            30.0, 1.0e-9, "Incorrect remaining time.");

        requireNear(result.getInterferencePercentage(),
            50.0, 1.0e-9, "Incorrect interference percentage.");

        const auto remaining =
            analyzer.findUnobstructedIntervals(result);

        require(remaining.size() == 2,
            "Incorrect remaining interval count.");

        std::cout
            << "       Raw overlap: "
            << result.getRawOverlapSeconds() << " s\n"
            << "       Merged overlap: "
            << result.getMergedOverlapSeconds() << " s\n"
            << "       Duplicate overlap: "
            << result.getDuplicateOverlapSeconds() << " s\n"
            << "       Interference: "
            << result.getInterferencePercentage() << "%\n";
    }

    void testFullExposureInterference()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {makeAnalysis(10001, -20, 100, {{-10, 80}})},
            {10001}
        );

        requireNear(result.getInterferenceRatio(),
            1.0, 1.0e-9, "Expected full exposure interference.");

        require(result.interferenceIntervals.front()
                    .isClippedByExposure(),
            "Exposure clipping flag is missing.");

        require(analyzer.findUnobstructedIntervals(result).empty(),
            "No remaining interval should exist.");
    }

    void testNoInterference()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {makeAnalysis(10001, -10, 100, {{70, 90}})},
            {10001}
        );

        require(result.hasCompleteCoverage(),
            "Expected complete coverage.");

        require(!result.hasDetectedInterference(),
            "Unexpected interference.");

        requireNear(result.getInterferenceRatio(),
            0.0, 1.0e-9, "Expected zero interference ratio.");

        requireNear(result.getNoDetectedInterferenceSeconds(),
            60.0, 1.0e-9, "Incorrect remaining exposure time.");

        require(
            analyzer.findUnobstructedIntervals(result).size() == 1,
            "Expected one remaining interval."
        );
    }

    void testPartialAndMissingCoverage()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {
                makeAnalysis(10001, -10, 100, {}),
                makeAnalysis(10002, 0, 30, {})
            },
            {10001, 10002, 10003}
        );

        require(result.getExpectedSatelliteCount() == 3,
            "Incorrect expected satellite count.");

        require(result.getFullyCoveredSatelliteCount() == 1,
            "Incorrect fully covered count.");

        require(result.getIncompleteSatelliteCount() == 2,
            "Incorrect incomplete satellite count.");

        requireNear(result.coverage[1].getCoveredDurationSeconds(),
            30.0, 1.0e-9, "Incorrect partial coverage.");

        require(!result.coverage[2].hasAnalysis(),
            "Missing satellite analysis was not detected.");

        require(!result.hasCompleteCoverage(),
            "Incomplete coverage reported as complete.");

        require(result.hasQualityWarnings(),
            "Missing coverage warning.");
    }

    void testEmptySatelliteList()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(), {}, {}
        );

        require(!result.hasCompleteCoverage(),
            "Empty satellite list must not imply complete coverage.");

        require(result.hasQualityWarnings(),
            "Empty satellite list warning is missing.");
    }

    void testInstantaneousContact()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {
                makeAnalysis(
                    10001, -10, 100,
                    {{0, 0}, {30, 30}, {60, 60}}
                )
            },
            {10001}
        );

        // 종료 시각 60초의 접촉은 반개구간에서 제외
        require(result.instantaneousContactCount == 2,
            "Incorrect instantaneous contact count.");

        require(result.hasDetectedContact(),
            "Contact was not detected.");

        require(!result.hasDetectedInterference(),
            "Zero-duration contact counted as interference.");

        requireNear(result.getMergedOverlapSeconds(),
            0.0, 1.0e-9, "Contact must have zero duration.");
    }

    void testSourceClippedEvent()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {makeAnalysis(10001, 10, 100, {{10, 30}})},
            {10001}
        );

        const auto& interval =
            result.interferenceIntervals.front();

        require(interval.sourceEntryClipped,
            "Source entry clipping flag was lost.");

        require(interval.isSourceEventClipped(),
            "Source clipping was not recognized.");

        require(!interval.hasUnconvergedBoundary(),
            "Clipped entry incorrectly marked unconverged.");

        require(!result.hasCompleteCoverage(),
            "Partial coverage was not detected.");
    }

    void testQualityWarningPropagation()
    {
        const ExposureInterferenceAnalyzer analyzer;

        auto source =
            makeAnalysis(10001, -10, 100, {{10, 30}});

        source.usedApproximateFrameTransform = true;
        source.events[0].usedApproximateFrameTransform = true;

        source.events[0].entryRefined = false;
        source.unconvergedBoundaries = 1;

        source.events[0].closestApproachRefined = false;
        source.unconvergedClosestApproaches = 1;
        source.suspectedDiscontinuousEvents.push_back(0);

        const auto result = analyzer.analyze(
            makeExposure(),
            {source},
            {10001}
        );

        require(result.usesApproximateFrameTransform(),
            "Frame approximation warning was lost.");

        require(result.hasSuspectedDiscontinuity(),
            "Discontinuity warning was lost.");

        require(result.hasRefinementWarnings(),
            "Refinement warning was lost.");

        require(result.hasQualityWarnings(),
            "Quality warning was lost.");
    }

    // ====================================
    // 7. 잘못된 원본 분석 검증
    // ====================================

    void testInvalidSatelliteList()
    {
        const ExposureInterferenceAnalyzer analyzer;

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(), {}, {10001, 10001}
                );
            },
            "Duplicate expected satellite must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(makeExposure(), {}, {0});
            },
            "Invalid NORAD ID must be rejected."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(),
                    {makeAnalysis(10002, -10, 100, {})},
                    {10001}
                );
            },
            "Unexpected satellite analysis must be rejected."
        );
    }

    void testDuplicateSourceAnalysis()
    {
        const ExposureInterferenceAnalyzer analyzer;

        const auto source =
            makeAnalysis(10001, -10, 100, {{10, 30}});

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(),
                    {source, source},
                    {10001}
                );
            },
            "Duplicate source analysis must be rejected."
        );
    }

    void testInvalidSourceEvent()
    {
        const ExposureInterferenceAnalyzer analyzer;

        auto source =
            makeAnalysis(10001, -10, 100, {{10, 30}});

        source.events[0].noradId = 99999;

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(), {source}, {10001}
                );
            },
            "Inconsistent event identity must be rejected."
        );

        source =
            makeAnalysis(10001, -10, 100, {{10, 110}});

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(), {source}, {10001}
                );
            },
            "Event outside analysis range must be rejected."
        );

        source =
            makeAnalysis(10001, -10, 100, {{10, 30}});

        source.suspectedDiscontinuousEvents.push_back(5);

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(), {source}, {10001}
                );
            },
            "Invalid warning index must be rejected."
        );

        source = makeAnalysis(
            10001, -10, 100,
            {{10, 40}, {20, 50}}
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    makeExposure(), {source}, {10001}
                );
            },
            "Overlapping source events must be rejected."
        );
    }

    // ====================================
    // 8. 전체 관측 세션 검증
    // ====================================

    void testSessionInterference()
    {
        ObservationSession session("SESSION-1", "M31 Session");

        session.addRepeatedExposures(
            "EXP", "M31", timeAt(0), 60.0, 10.0, 4
        );

        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            session,
            {
                makeAnalysis(
                    10001, -10, 300,
                    {{10, 25}, {150, 180}}
                )
            },
            {10001}
        );

        require(result.getExposureCount() == 4,
            "Incorrect session exposure count.");

        require(result.getAffectedExposureCount() == 2,
            "Incorrect affected exposure count.");

        require(result.hasCompleteCoverage(),
            "Incomplete session coverage.");

        requireNear(result.getTotalExposureSeconds(),
            240.0, 1.0e-9, "Incorrect total exposure.");

        requireNear(result.getTotalInterferenceSeconds(),
            45.0, 1.0e-9, "Incorrect total interference.");

        requireNear(result.getTotalNoDetectedInterferenceSeconds(),
            195.0, 1.0e-9, "Incorrect remaining duration.");

        requireNear(result.getInterferencePercentage(),
            18.75, 1.0e-9, "Incorrect session percentage.");

        requireNear(result.getAffectedExposureRatio(),
            0.5, 1.0e-9, "Incorrect affected exposure ratio.");

        std::cout
            << "       Total exposure: "
            << result.getTotalExposureSeconds() << " s\n"
            << "       Total interference: "
            << result.getTotalInterferenceSeconds() << " s\n"
            << "       Time interference ratio: "
            << result.getInterferencePercentage() << "%\n"
            << "       Affected exposure ratio: "
            << result.getAffectedExposureRatio() * 100.0 << "%\n";
    }

    void testMultipleTargetSession()
    {
        ObservationSession session("S1", "Multiple Targets");

        session.addExposure(
            makeExposure(0, 60, "EXP-1", "M31")
        );

        session.addExposure(
            makeExposure(70, 130, "EXP-2", "M42")
        );

        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            session,
            {
                makeAnalysis(
                    10001, -10, 150,
                    {{10, 30}}, "M31"
                ),
                makeAnalysis(
                    10001, -10, 150,
                    {{80, 90}}, "M42"
                )
            },
            {10001}
        );

        require(result.hasCompleteCoverage(),
            "Multiple target coverage failed.");

        requireNear(
            result.exposureResults[0].getMergedOverlapSeconds(),
            20.0, 1.0e-9, "Incorrect M31 overlap."
        );

        requireNear(
            result.exposureResults[1].getMergedOverlapSeconds(),
            10.0, 1.0e-9, "Incorrect M42 overlap."
        );

        requireNear(result.getTotalInterferenceSeconds(),
            30.0, 1.0e-9, "Incorrect multiple target overlap.");
    }

    // ====================================
    // 9. FOV Crossing Analyzer 연동 검증
    // ====================================

    void testSyntheticCrossingIntegration()
    {
        const FOVCrossingAnalyzer crossingAnalyzer;

        const auto crossing = crossingAnalyzer.analyze(
            timeAt(0),
            timeAt(60),
            "Synthetic Satellite",

            [](const TimePoint& time)
            {
                // 반경 1도인 시야
                //
                // 진입: 20초
                // 최근접: 25초
                // 이탈: 30초
                const double separation =
                    0.2 + 0.16 *
                    std::abs(secondsAt(time) - 25.0);

                return makeSample(
                    time, 10001, "M31", separation
                );
            }
        );

        require(crossing.getEventCount() == 1,
            "Synthetic crossing detection failed.");

        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            makeExposure(),
            {crossing},
            {10001}
        );

        require(result.hasCompleteCoverage(),
            "Synthetic integration coverage failed.");

        requireNear(result.getMergedOverlapSeconds(),
            10.0, 0.02, "Synthetic overlap duration failed.");

        requireNear(result.getInterferencePercentage(),
            100.0 / 6.0, 0.04,
            "Synthetic interference percentage failed.");

        std::cout
            << "       Synthetic crossing duration: "
            << crossing.getTotalDurationSeconds() << " s\n"
            << "       Exposure overlap: "
            << result.getMergedOverlapSeconds() << " s\n";
    }

    // ====================================
    // 10. 실제 ISS OMM 연동 검증
    // ====================================

    void testISSIntegration()
    {
        const auto records = OMMParser::loadFromFile(
            "data/samples/iss.csv"
        );

        require(!records.empty(), "ISS OMM file is empty.");

        SGP4Propagator propagator;
        propagator.initialize(records.front());

        const Observer observer(
            "ISS Test Observer",
            GeodeticCoordinate{36.8151, 127.1139, 0.0}
        );

        const auto catalog = TargetCatalogParser::loadFromFile(
            "data/samples/astronomical_targets.csv"
        );

        const auto& target = catalog.getById("M31");

        // Step 34에서 검출한 통과 이벤트 주변
        // 시각을 사용한다.
        const auto start = TimeUtils::parseISO8601(
            "2026-11-26T10:48:50Z"
        );

        const auto end = TimeUtils::parseISO8601(
            "2026-11-26T10:49:30Z"
        );

        const FOVCrossingAnalyzer crossingAnalyzer;

        const auto crossing = crossingAnalyzer.analyze(
            propagator,
            observer,
            target,
            FieldOfView::circular(60.0),
            "ISS",
            start,
            end
        );

        require(crossing.noradId == 25544,
            "Incorrect ISS NORAD ID.");

        require(crossing.getEventCount() == 1,
            "Expected ISS crossing event.");

        // 검출된 진입 시각: 약 10:49:00.867 UTC
        // 검출된 이탈 시각: 약 10:49:19.250 UTC
        //
        // 10:49:05 ~ 10:49:25 노출에서는
        // 약 14.25초가 중첩되어야 한다.
        const ExposureInterval exposure(
            "ISS-EXP-1",
            "M31",
            TimeUtils::parseISO8601(
                "2026-11-26T10:49:05Z"
            ),
            TimeUtils::parseISO8601(
                "2026-11-26T10:49:25Z"
            )
        );

        const ExposureInterferenceAnalyzer analyzer;

        const auto result = analyzer.analyze(
            exposure,
            {crossing},
            {25544}
        );

        require(result.hasCompleteCoverage(),
            "ISS exposure coverage failed.");

        require(result.getInterferenceCount() == 1,
            "Expected one ISS interference interval.");

        requireNear(result.getMergedOverlapSeconds(),
            14.25, 0.02, "Incorrect ISS overlap duration.");

        requireNear(result.getInterferencePercentage(),
            71.25, 0.1, "Incorrect ISS overlap percentage.");

        require(result.usesApproximateFrameTransform(),
            "ISS approximation warning was lost.");

        require(
            result.interferenceIntervals.front()
                .isStartClippedByExposure(),
            "ISS exposure clipping flag is missing."
        );

        std::cout
            << "       ISS NORAD ID: "
            << crossing.noradId << '\n'
            << "       ISS crossing duration: "
            << crossing.getTotalDurationSeconds() << " s\n"
            << "       Exposure duration: "
            << result.getExposureDurationSeconds() << " s\n"
            << "       ISS overlap duration: "
            << result.getMergedOverlapSeconds() << " s\n"
            << "       ISS interference ratio: "
            << result.getInterferencePercentage() << "%\n";
    }
}

// ====================================
// 11. Main
// ====================================

int main()
{
    std::cout
        << std::setprecision(12)
        << "====================================\n"
        << "ORBIT-Lab Exposure Interference Test\n"
        << "====================================\n\n";

    runTest("Exposure duration", testExposureDuration);
    runTest("Half-open interval", testHalfOpenInterval);
    runTest("Exposure overlap", testExposureOverlap);
    runTest("Zero overlap", testZeroOverlap);
    runTest("Invalid exposure rejection", testInvalidExposure);

    runTest("Empty session", testEmptySession);
    runTest("Repeated exposures", testRepeatedExposures);
    runTest("Exposure ordering", testExposureOrdering);
    runTest("Duplicate exposure rejection", testDuplicateExposure);
    runTest("Overlapping exposure rejection", testOverlappingExposure);
    runTest("Repeated exposure rollback", testRepeatedExposureRollback);
    runTest("Invalid repeated schedule", testInvalidRepeatedSchedule);
    runTest("Target filtering and removal", testTargetFilteringAndRemoval);

    runTest("Overlapping interval merge", testOverlappingMerge);
    runTest("Adjacent interval merge", testAdjacentMerge);
    runTest("Nested and duplicate merge", testNestedAndDuplicateMerge);
    runTest("Disjoint interval merge", testDisjointMerge);
    runTest("Clipping and complement", testClipAndComplement);
    runTest("Invalid merge rejection", testInvalidMerge);

    runTest("Single interference", testSingleInterference);
    runTest("Multiple satellite interference", testMultipleSatelliteInterference);
    runTest("Full exposure interference", testFullExposureInterference);
    runTest("No interference", testNoInterference);
    runTest("Partial and missing coverage", testPartialAndMissingCoverage);
    runTest("Empty satellite list", testEmptySatelliteList);
    runTest("Instantaneous contact", testInstantaneousContact);
    runTest("Source clipped event", testSourceClippedEvent);
    runTest("Quality warning propagation", testQualityWarningPropagation);

    runTest("Invalid satellite list", testInvalidSatelliteList);
    runTest("Duplicate source analysis", testDuplicateSourceAnalysis);
    runTest("Invalid source event", testInvalidSourceEvent);

    runTest("Session interference", testSessionInterference);
    runTest("Multiple target session", testMultipleTargetSession);

    runTest("Synthetic crossing integration", testSyntheticCrossingIntegration);
    runTest("ISS OMM integration", testISSIntegration);

    std::cout
        << "\n====================================\n"
        << "Total tests : " << passedTests + failedTests << '\n'
        << "Passed      : " << passedTests << '\n'
        << "Failed      : " << failedTests << '\n'
        << "Result      : "
        << (failedTests == 0 ? "PASS" : "FAIL")
        << "\n====================================\n";

    return failedTests == 0 ? 0 : 1;
}