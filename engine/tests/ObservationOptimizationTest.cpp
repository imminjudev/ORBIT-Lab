#include "astronomy/ObservationScheduleOptimizer.hpp"
#include "astronomy/ObservationVisibilityAnalyzer.hpp"
#include "astronomy/ObservationScheduleScorer.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "astronomy/SatelliteBrightnessCalculator.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orbit;

namespace
{
    using TimePoint = TimeUtils::TimePoint;
    using Config = ObservationOptimizationConfig;
    using Request = ObservationOptimizationRequest;
    using Result = ObservationOptimizationResult;
    using Candidate = ObservationScheduleCandidate;
    using Status = ObservationCandidateStatus;
    using Objective = ObservationOptimizationObjective;
    using Strategy = ObservationOptimizationStrategy;
    using Optimizer = ObservationScheduleOptimizer;

    // ====================================
    // 1. Test Utilities
    // ====================================

    std::size_t passed = 0;
    std::size_t failed = 0;

    const TimePoint BASE_TIME =
        TimeUtils::parseISO8601(
            "2026-11-26T10:00:00Z"
        );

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
        if (!std::isfinite(actual) ||
            std::abs(actual - expected) > tolerance)
        {
            throw std::runtime_error(
                message +
                " | Expected: " + std::to_string(expected) +
                " | Actual: " + std::to_string(actual)
            );
        }
    }

    template<typename Function>
    void requireThrows(Function&& function)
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

        require(thrown, "Expected exception.");
    }

    template<typename Function>
    void runTest(
        const std::string& name,
        Function&& function
    )
    {
        try
        {
            function();

            ++passed;

            std::cout
                << "[PASS] " << name << '\n';
        }
        catch (const std::exception& exception)
        {
            ++failed;

            std::cerr
                << "[FAIL] " << name
                << " : " << exception.what()
                << '\n';
        }
    }

    TimePoint at(double seconds)
    {
        return BASE_TIME +
            std::chrono::duration_cast<TimePoint::duration>(
                std::chrono::duration<double>(seconds)
            );
    }

    double secondsFromBase(const TimePoint& time)
    {
        return std::chrono::duration<double>(
            time - BASE_TIME
        ).count();
    }

    Config makeConfig()
    {
        Config config;

        config.searchStepSeconds = 10.0;
        config.visibilityStepSeconds = 5.0;

        config.objective =
            Objective::MinimizeGeometricInterference;

        return config;
    }

    Request makeRequest()
    {
        return Request(
            "M31",
            at(0),
            at(60),
            20.0,
            0.0,
            1
        );
    }

    ObservationVisibilitySample makeSample(
        const TimePoint& time,
        double targetAltitude = 50.0,
        double solarAltitude = -25.0
    )
    {
        ObservationVisibilitySample sample;

        sample.timestamp = time;

        sample.targetAltitudeDeg = targetAltitude;
        sample.solarAltitudeDeg = solarAltitude;

        sample.targetVisible = targetAltitude >= 20.0;
        sample.darkEnough = solarAltitude <= -18.0;

        return sample;
    }

    // 통과 이벤트가 없는 정상 분석 결과
    FOVCrossingAnalysisResult makeClearAnalysis(
        const Request& request,
        const Config& config
    )
    {
        FOVCrossingAnalysisResult analysis;

        analysis.noradId = 25544;
        analysis.satelliteName = "Synthetic Satellite";

        analysis.targetId = request.getTargetId();
        analysis.targetName = "Andromeda Galaxy";

        analysis.startTime =
            request.getEarliestStartTime();

        analysis.endTime =
            request.getLatestEndTime();

        analysis.config = config.crossingConfig;

        analysis.samplingEvaluations =
            static_cast<std::size_t>(
                std::ceil(
                    request.getSearchWindowSeconds() /
                    config.crossingConfig.getEffectiveStepSeconds()
                )
            ) + 1;

        analysis.maximumSampleGapSeconds =
            config.crossingConfig.getEffectiveStepSeconds();

        analysis.usedApproximateFrameTransform = true;

        return analysis;
    }

    Result optimizeClear(
        const Request& request,
        const Config& config,
        const Optimizer::VisibilityEvaluator& evaluator
    )
    {
        const Optimizer optimizer(config);

        const auto analysis = makeClearAnalysis(
            request,
            optimizer.getConfig()
        );

        // 이벤트가 없으므로 밝기 평가가 호출되면 오류
        const Optimizer::BrightnessEvaluator brightnessEvaluator =
            [](const SatellitePhotometricProperties&,
               const TimePoint&) -> SatelliteBrightnessResult
            {
                throw std::logic_error(
                    "Unexpected brightness evaluation."
                );
            };

        return optimizer.optimize(
            request,
            {analysis},
            {25544},
            {},
            evaluator,
            brightnessEvaluator
        );
    }

    Result optimizeClear(
        const Request& request,
        const Config& config
    )
    {
        return optimizeClear(
            request,
            config,
            [](const TimePoint& time)
            {
                return makeSample(time);
            }
        );
    }

    Candidate makeCandidate(const Request& request)
    {
        Candidate candidate;

        candidate.startTime =
            request.getEarliestStartTime();

        candidate.endTime =
            request.getBaselineSession().getEndTime();

        candidate.sessionDurationSeconds =
            request.getRequiredSessionSeconds();

        candidate.totalExposureSeconds =
            request.getTotalExposureSeconds();

        candidate.exposureCount =
            request.getExposureCount();

        candidate.minimumTargetAltitudeDeg = 45.0;
        candidate.maximumTargetAltitudeDeg = 45.0;
        candidate.averageTargetAltitudeDeg = 45.0;

        candidate.minimumSolarAltitudeDeg = -25.0;
        candidate.maximumSolarAltitudeDeg = -25.0;

        candidate.visibilityEvaluations = 5;

        candidate.geometricAnalysisPerformed = true;
        candidate.geometricCoverageComplete = true;

        candidate.brightnessAnalysisPerformed = true;
        candidate.brightnessCoverageComplete = true;

        return candidate;
    }

    // ====================================
    // 2. Configuration Tests
    // ====================================

    void testDefaultConfig()
    {
        const Config config;

        config.validate();

        require(
            config.usesBrightnessAnalysis(),
            "Default objective must use brightness."
        );

        requireNear(
            config.getTotalWeight(),
            1.0,
            1e-12,
            "Default weight sum"
        );
    }

    void testInvalidConfig()
    {
        Config config;

        config.searchStepSeconds = 0.0;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.visibilityStepSeconds = -1.0;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.maxCandidates = 0;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.maximumBrightInterferenceRatio = 1.5;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.minimumTargetAltitudeDeg = 91.0;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.searchStepSeconds =
            std::numeric_limits<double>::quiet_NaN();

        requireThrows([&]() { config.validate(); });
    }

    void testZeroBalancedWeights()
    {
        Config config;

        config.geometricInterferenceWeight = 0.0;
        config.brightInterferenceWeight = 0.0;
        config.targetAltitudeWeight = 0.0;
        config.delayWeight = 0.0;

        requireThrows([&]() { config.validate(); });
    }

    // ====================================
    // 3. Request Tests
    // ====================================

    void testRequest()
    {
        const Request request(
            "M31",
            at(0),
            at(120),
            20.0,
            5.0,
            3,
            -30.0
        );

        requireNear(
            request.getRequiredSessionSeconds(),
            70.0,
            1e-9,
            "Required session"
        );

        requireNear(
            request.getTotalExposureSeconds(),
            60.0,
            1e-9,
            "Total exposure"
        );

        requireNear(
            request.getMaximumDelaySeconds(),
            50.0,
            1e-9,
            "Maximum delay"
        );

        requireNear(
            request.getPositionAngleDeg(),
            330.0,
            1e-9,
            "Position angle"
        );

        require(
            request.getLatestStartTime() == at(50),
            "Latest start mismatch."
        );
    }

    void testInvalidRequest()
    {
        requireThrows([]()
        {
            Request("", at(0), at(60), 20, 0, 1);
        });

        requireThrows([]()
        {
            Request("M31", at(60), at(0), 20, 0, 1);
        });

        requireThrows([]()
        {
            Request("M31", at(0), at(60), 0, 0, 1);
        });

        requireThrows([]()
        {
            Request("M31", at(0), at(60), 20, -1, 1);
        });

        requireThrows([]()
        {
            Request("M31", at(0), at(60), 20, 0, 0);
        });

        requireThrows([]()
        {
            Request("M31", at(0), at(10), 20, 0, 1);
        });
    }

    void testSessionGeneration()
    {
        const Request request(
            "M31",
            at(0),
            at(120),
            20,
            5,
            3
        );

        const auto session =
            request.createSession(at(50));

        require(
            session.size() == 3,
            "Exposure count mismatch."
        );

        require(
            session.getStartTime() == at(50),
            "Session start mismatch."
        );

        require(
            session.getEndTime() == at(120),
            "Session end mismatch."
        );

        requireNear(
            session.getTotalExposureSeconds(),
            60.0,
            1e-9,
            "Exposure duration"
        );

        requireThrows([&]()
        {
            request.createSession(at(51));
        });

        requireThrows([&]()
        {
            request.createSession(at(-1));
        });
    }

    // ====================================
    // 4. Visibility Tests
    // ====================================

    void testFullyEligibleVisibility()
    {
        const ObservationVisibilityAnalyzer analyzer(
            makeConfig()
        );

        const auto result = analyzer.analyze(
            "M31", at(0), at(20),
            [](const TimePoint& time)
            {
                return makeSample(time);
            }
        );

        require(result.isFullyEligible(), "Not eligible.");

        require(result.evaluations == 5, "Sample count.");

        require(
            result.eligibleWindows.size() == 1,
            "Window merge failed."
        );

        requireNear(
            result.eligibleDurationSeconds,
            20.0, 1e-9, "Eligible duration"
        );

        requireNear(
            result.getEligibleRatio(),
            1.0, 1e-9, "Eligible ratio"
        );
    }

    void testPartialVisibility()
    {
        const ObservationVisibilityAnalyzer analyzer(
            makeConfig()
        );

        const auto result = analyzer.analyze(
            "M31", at(0), at(20),
            [](const TimePoint& time)
            {
                return makeSample(
                    time,
                    time < at(10) ? 10.0 : 50.0
                );
            }
        );

        require(
            !result.isFullyEligible(),
            "Partial visibility must be rejected."
        );

        require(
            result.eligibleWindows.size() == 1,
            "Eligible window count."
        );

        require(
            result.eligibleWindows.front().startTime ==
                at(10),
            "Eligible window start."
        );

        requireNear(
            result.eligibleDurationSeconds,
            10.0, 1e-9, "Eligible duration"
        );
    }

    void testDarkSky()
    {
        Config config = makeConfig();

        const auto evaluator =
            [](const TimePoint& time)
            {
                return makeSample(time, 50.0, -5.0);
            };

        const ObservationVisibilityAnalyzer strict(config);

        const auto first = strict.analyze(
            "M31", at(0), at(20), evaluator
        );

        require(!first.isFullyEligible(), "Sky too bright.");

        config.requireDarkSky = false;

        const ObservationVisibilityAnalyzer relaxed(config);

        const auto second = relaxed.analyze(
            "M31", at(0), at(20), evaluator
        );

        require(
            second.isFullyEligible(),
            "Relaxed sky condition failed."
        );

        require(
            !second.darkSkySatisfied,
            "Physical darkness flag must remain false."
        );
    }

    void testWeightedAverageAltitude()
    {
        const ObservationVisibilityAnalyzer analyzer(
            makeConfig()
        );

        const auto result = analyzer.analyze(
            "M31", at(0), at(12),
            [](const TimePoint& time)
            {
                return makeSample(
                    time,
                    30.0 + secondsFromBase(time)
                );
            }
        );

        requireNear(
            result.averageTargetAltitudeDeg,
            36.0, 1e-9, "Weighted altitude"
        );

        require(
            result.evaluations == 4,
            "Fractional cell evaluation count."
        );

        requireNear(
            result.maximumSampleGapSeconds,
            5.0, 1e-9, "Maximum sample gap"
        );
    }

    void testSessionVisibility()
    {
        const Request request(
            "M31",
            at(0),
            at(60),
            10, 5, 2
        );

        const ObservationVisibilityAnalyzer analyzer(
            makeConfig()
        );

        const auto result = analyzer.analyze(
            request.getBaselineSession(),
            "M31",
            [](const TimePoint& time)
            {
                // 노출 사이의 대기 시간에만 관측 불가
                const bool idle =
                    time > at(10) && time < at(15);

                return makeSample(
                    time,
                    idle ? 0.0 : 50.0
                );
            }
        );

        require(result.isFullyEligible(), "Session eligibility.");

        require(result.evaluations == 6, "Session samples.");

        requireNear(
            result.totalExposureSeconds,
            20.0, 1e-9, "Exposure duration"
        );

        requireNear(
            result.eligibleExposureSeconds,
            20.0, 1e-9, "Eligible exposure"
        );
    }

    void testInvalidVisibilitySamples()
    {
        const ObservationVisibilityAnalyzer analyzer(
            makeConfig()
        );

        requireThrows([&]()
        {
            analyzer.analyze(
                "M31", at(0), at(20),
                [](const TimePoint& time)
                {
                    return makeSample(
                        time + std::chrono::seconds(1)
                    );
                }
            );
        });

        requireThrows([&]()
        {
            analyzer.analyze(
                "M31", at(0), at(20),
                [](const TimePoint& time)
                {
                    return makeSample(time, 100.0);
                }
            );
        });
    }

    void testVisibilityBudget()
    {
        Config config = makeConfig();

        config.maxVisibilityEvaluations = 4;

        const ObservationVisibilityAnalyzer analyzer(
            config
        );

        requireThrows([&]()
        {
            analyzer.analyze(
                "M31", at(0), at(20),
                [](const TimePoint& time)
                {
                    return makeSample(time);
                }
            );
        });
    }

    // ====================================
    // 5. Scoring Tests
    // ====================================

    void testBalancedScore()
    {
        const auto request = makeRequest();

        Config config;

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 10.0;
        candidate.brightOverlapSeconds = 4.0;

        candidate.geometricAffectedExposureCount = 1;
        candidate.brightAffectedExposureCount = 1;

        const ObservationScheduleScorer scorer(config);

        scorer.score(candidate, request);

        require(candidate.isEligible(), "Candidate rejected.");

        // 0.3 * 0.5 + 0.5 * 0.2 + 0.1 * 0.5
        requireNear(
            candidate.objectiveCost,
            0.3, 1e-12, "Balanced objective"
        );
    }

    void testGeometricObjective()
    {
        const auto request = makeRequest();

        const auto config = makeConfig();

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 8.0;
        candidate.geometricAffectedExposureCount = 1;

        const ObservationScheduleScorer scorer(config);

        scorer.score(candidate, request);

        requireNear(
            candidate.objectiveCost,
            0.4, 1e-12, "Geometric objective"
        );
    }

    void testBrightnessObjective()
    {
        const auto request = makeRequest();

        Config config;

        config.objective =
            Objective::MinimizeBrightInterference;

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 10.0;
        candidate.brightOverlapSeconds = 2.0;

        candidate.geometricAffectedExposureCount = 1;
        candidate.brightAffectedExposureCount = 1;

        const ObservationScheduleScorer scorer(config);

        scorer.score(candidate, request);

        requireNear(
            candidate.objectiveCost,
            0.1, 1e-12, "Brightness objective"
        );
    }

    void testGeometricConstraint()
    {
        const auto request = makeRequest();

        Config config = makeConfig();

        config.maximumGeometricInterferenceRatio = 0.2;

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 10.0;
        candidate.geometricAffectedExposureCount = 1;

        const ObservationScheduleScorer scorer(config);

        scorer.score(candidate, request);

        require(
            candidate.status ==
                Status::ExcessiveGeometricInterference,
            "Incorrect constraint classification."
        );

        require(
            !candidate.hasFiniteCost(),
            "Rejected candidate has finite cost."
        );
    }

    void testBrightnessConstraint()
    {
        const auto request = makeRequest();

        Config config;

        config.maximumBrightInterferenceRatio = 0.1;

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 10.0;
        candidate.brightOverlapSeconds = 5.0;

        candidate.geometricAffectedExposureCount = 1;
        candidate.brightAffectedExposureCount = 1;

        const ObservationScheduleScorer scorer(config);

        scorer.score(candidate, request);

        require(
            candidate.status ==
                Status::ExcessiveBrightInterference,
            "Incorrect brightness constraint."
        );
    }

    void testUnknownConstraint()
    {
        const auto request = makeRequest();

        Config config;

        config.requireCompleteCoverage = false;
        config.maximumUnknownInterferenceRatio = 0.1;

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 10.0;
        candidate.geometricAffectedExposureCount = 1;
        candidate.unknownOverlapSeconds = 5.0;

        candidate.brightnessCoverageComplete = false;

        const ObservationScheduleScorer scorer(config);

        scorer.score(candidate, request);

        require(
            candidate.status ==
                Status::ExcessiveUnknownInterference,
            "Unknown interference constraint."
        );
    }

    void testIncompleteCoveragePenalty()
    {
        const auto request = makeRequest();

        Config config = makeConfig();

        auto candidate = makeCandidate(request);

        candidate.geometricCoverageComplete = false;

        const ObservationScheduleScorer strict(config);

        strict.score(candidate, request);

        require(
            candidate.status == Status::IncompleteCoverage,
            "Incomplete coverage must be rejected."
        );

        config.requireCompleteCoverage = false;

        const ObservationScheduleScorer relaxed(config);

        relaxed.score(candidate, request);

        require(
            candidate.isEligible(),
            "Relaxed coverage failed."
        );

        requireNear(
            candidate.unknownPenalty,
            1.0, 1e-12, "Unknown penalty"
        );

        requireNear(
            candidate.objectiveCost,
            1.0, 1e-12, "Incomplete coverage cost"
        );
    }

    void testInvalidCandidate()
    {
        const auto request = makeRequest();

        const ObservationScheduleScorer scorer(
            makeConfig()
        );

        auto candidate = makeCandidate(request);

        candidate.geometricOverlapSeconds = 2.0;
        candidate.brightOverlapSeconds = 3.0;

        requireThrows([&]()
        {
            scorer.score(candidate, request);
        });
    }
    
    // ====================================
    // 6. Optimization Tests
    // ====================================

    void testExhaustiveSearch()
    {
        const auto request = makeRequest();

        const auto result = optimizeClear(
            request,
            makeConfig()
        );

        require(
            result.isExhaustiveSearchCompleted(),
            "Exhaustive search incomplete."
        );

        require(
            result.getCandidateCount() == 5,
            "Candidate count mismatch."
        );

        require(
            result.getEligibleCandidateCount() == 5,
            "Eligible candidate count."
        );

        require(
            result.totalVisibilityEvaluations == 25,
            "Visibility evaluation count."
        );

        require(
            result.getBestCandidate()->startTime == at(0),
            "Earliest tied candidate must win."
        );

        requireNear(
            result.getSearchCompletionRatio(),
            1.0, 1e-12, "Completion ratio"
        );
    }

    void testFractionalSearchGrid()
    {
        const Request request(
            "M31",
            at(0),
            at(65),
            20, 0, 1
        );

        const auto result = optimizeClear(
            request,
            makeConfig()
        );

        require(
            result.totalSearchPositions == 6,
            "Fractional search position count."
        );

        require(
            result.candidates.back().startTime == at(45),
            "Latest start was not evaluated."
        );

        require(
            result.isExhaustiveSearchCompleted(),
            "Fractional grid incomplete."
        );
    }

    void testSingleSearchPosition()
    {
        const Request request(
            "M31", at(0), at(20), 20, 0, 1
        );

        const auto result = optimizeClear(
            request,
            makeConfig()
        );

        require(result.hasSolution(), "Missing solution.");

        require(
            result.getCandidateCount() == 1,
            "Expected one candidate."
        );

        require(
            result.getBestCandidate()->delaySeconds == 0.0,
            "Unexpected delay."
        );
    }

    void testGreedySearch()
    {
        Config config = makeConfig();

        config.strategy = Strategy::GreedySearch;

        const auto result = optimizeClear(
            makeRequest(),
            config
        );

        require(result.hasSolution(), "Missing solution.");

        require(result.stoppedEarly, "Greedy did not stop.");

        require(
            result.getCandidateCount() == 2,
            "Greedy candidate count."
        );

        require(
            !result.isExhaustiveSearchCompleted(),
            "Greedy cannot claim exhaustive completion."
        );
    }

    void testRejectedBaseline()
    {
        const auto result = optimizeClear(
            makeRequest(),
            makeConfig(),
            [](const TimePoint& time)
            {
                return makeSample(
                    time,
                    time < at(20) ? 10.0 : 50.0
                );
            }
        );

        require(result.hasSolution(), "Missing solution.");

        require(
            !result.hasEligibleBaseline(),
            "Baseline should be rejected."
        );

        require(
            result.hasImprovement(),
            "Expected feasibility improvement."
        );

        require(
            result.getBestCandidate()->startTime == at(20),
            "Wrong recommended start."
        );

        require(
            !result.getObjectiveCostReduction().has_value(),
            "Rejected baseline has no comparable cost."
        );
    }

    void testNoSolution()
    {
        const auto result = optimizeClear(
            makeRequest(),
            makeConfig(),
            [](const TimePoint& time)
            {
                return makeSample(time, 5.0);
            }
        );

        require(
            !result.hasSolution(),
            "Unexpected solution."
        );

        require(
            result.getRejectedCandidateCount() == 5,
            "Rejected candidate count."
        );

        require(
            result.isExhaustiveSearchCompleted(),
            "Search should still complete."
        );
    }

    void testCandidateBudget()
    {
        Config config = makeConfig();

        config.maxCandidates = 2;

        const auto result = optimizeClear(
            makeRequest(),
            config
        );

        require(
            result.candidateLimitReached,
            "Candidate limit not detected."
        );

        require(
            result.getCandidateCount() == 2,
            "Candidate limit exceeded."
        );

        require(
            !result.searchCompleted,
            "Incomplete search marked completed."
        );

        requireNear(
            result.getSearchCompletionRatio(),
            0.4, 1e-12, "Completion ratio"
        );
    }

    void testOptimizationVisibilityBudget()
    {
        Config config = makeConfig();

        config.maxVisibilityEvaluations = 10;

        const auto result = optimizeClear(
            makeRequest(),
            config
        );

        require(
            result.stoppedEarly,
            "Visibility budget did not stop search."
        );

        require(
            result.getCandidateCount() == 2,
            "Visibility candidate count."
        );

        require(
            result.totalVisibilityEvaluations == 10,
            "Visibility budget mismatch."
        );
    }

    void testInsufficientInitialBudget()
    {
        Config config = makeConfig();

        config.maxVisibilityEvaluations = 4;

        const auto result = optimizeClear(
            makeRequest(),
            config
        );

        require(
            result.getCandidateCount() == 0,
            "Partial candidate must not be evaluated."
        );

        require(
            result.stoppedEarly && !result.hasSolution(),
            "Invalid initial budget handling."
        );

        require(
            result.getBaselineCandidate() == nullptr,
            "Unexpected baseline."
        );
    }

    void testCandidateRanking()
    {
        Config config;

        config.searchStepSeconds = 10.0;
        config.visibilityStepSeconds = 5.0;

        config.geometricInterferenceWeight = 0.0;
        config.brightInterferenceWeight = 0.0;
        config.targetAltitudeWeight = 1.0;
        config.delayWeight = 0.0;

        const auto result = optimizeClear(
            makeRequest(),
            config,
            [](const TimePoint& time)
            {
                return makeSample(
                    time,
                    30.0 + secondsFromBase(time) * 0.5
                );
            }
        );

        const auto ranked = result.getRankedCandidates();

        require(
            ranked.size() == 5,
            "Ranked candidate count."
        );

        require(
            ranked.front().startTime == at(40),
            "Highest average altitude must win."
        );

        for (std::size_t i = 0; i < ranked.size(); ++i)
        {
            require(
                ranked[i].rank == i + 1,
                "Invalid candidate rank."
            );

            if (i > 0)
            {
                require(
                    ranked[i - 1].objectiveCost <=
                        ranked[i].objectiveCost,
                    "Incorrect cost ordering."
                );
            }
        }

        require(
            result.hasImprovement(),
            "Expected objective improvement."
        );

        requireNear(
            result.getTargetAltitudeImprovementDeg().value(),
            20.0, 1e-9, "Altitude improvement"
        );
    }

    void testRecommendedSession()
    {
        const auto request = makeRequest();

        const auto result = optimizeClear(
            request,
            makeConfig()
        );

        const auto session =
            result.createRecommendedSession(request);

        require(
            session.has_value(),
            "Recommended session missing."
        );

        require(
            session->getStartTime() ==
                result.getBestCandidate()->startTime,
            "Recommended session start."
        );

        requireNear(
            session->getTotalExposureSeconds(),
            20.0, 1e-9, "Recommended exposure"
        );

        require(
            !result.getGeometricReductionPercentage()
                .has_value(),
            "Zero baseline reduction percentage undefined."
        );
    }

    void testMissingCoverage()
    {
        const auto request = makeRequest();

        const Optimizer optimizer(makeConfig());

        const auto result = optimizer.optimize(
            request,
            {},
            {25544},
            {},
            [](const TimePoint& time)
            {
                return makeSample(time);
            }
        );

        require(
            !result.hasSolution(),
            "Missing coverage must not be accepted."
        );

        require(
            result.getStatusCount(
                Status::IncompleteCoverage
            ) == 5,
            "Coverage rejection count."
        );
    }

    // ====================================
    // 7. Real ISS Integration Tests
    // ====================================

    struct ISSFixture
    {
        TimePoint start =
            TimeUtils::parseISO8601(
                "2026-11-26T10:49:05Z"
            );

        TimePoint end =
            TimeUtils::parseISO8601(
                "2026-11-26T10:50:05Z"
            );

        Observer observer{
            "Test Observer",
            GeodeticCoordinate{
                36.8151, 127.1139, 0.0
            }
        };

        FieldOfView fieldOfView =
            FieldOfView::circular(60.0);

        AstronomicalTarget target =
            TargetCatalogParser::loadFromFile(
                "data/samples/astronomical_targets.csv"
            ).getById("M31");

        Optimizer::PropagatorCatalog propagators;

        Optimizer::PhotometricCatalog properties;

        ISSFixture()
        {
            const auto records =
                OMMParser::loadFromFile(
                    "data/samples/iss.csv"
                );

            require(
                !records.empty(),
                "ISS catalog is empty."
            );

            auto& propagator =
                propagators.try_emplace(25544)
                    .first->second;

            propagator.initialize(records.front());

            properties.try_emplace(
                25544,
                25544,
                100.0,
                0.3,
                PhotometricPropertySource::Assumed
            );
        }

        Request makeRequest() const
        {
            return Request(
                target.getId(),
                start,
                end,
                20.0,
                0.0,
                1
            );
        }
    };

    Config makeISSConfig()
    {
        Config config = makeConfig();

        config.searchStepSeconds = 5.0;
        config.visibilityStepSeconds = 5.0;

        config.crossingConfig.stepSeconds = 1.0;
        config.crossingConfig.maxSubstepSeconds = 1.0;
        config.crossingConfig.timeToleranceSeconds = 0.01;

        config.brightnessConfig.samplingStepSeconds = 1.0;

        config.requireDarkSky = true;

        return config;
    }

    Result optimizeISS(
        const ISSFixture& fixture,
        const Config& config
    )
    {
        const Optimizer optimizer(config);

        return optimizer.optimize(
            fixture.makeRequest(),
            fixture.target,
            fixture.observer,
            fixture.fieldOfView,
            fixture.propagators,
            fixture.properties
        );
    }

    void testRealVisibility()
    {
        const ISSFixture fixture;

        const ObservationVisibilityAnalyzer analyzer(
            makeISSConfig()
        );

        const auto sample = analyzer.evaluate(
            fixture.target,
            fixture.observer,
            fixture.start
        );

        require(
            sample.timestamp == fixture.start,
            "Visibility timestamp."
        );

        require(
            sample.targetVisible,
            "M31 is below minimum altitude."
        );

        require(
            sample.darkEnough,
            "Expected astronomical darkness."
        );

        std::cout
            << "       Target altitude: "
            << sample.targetAltitudeDeg << " deg\n"

            << "       Solar altitude: "
            << sample.solarAltitudeDeg << " deg\n";
    }

    void testISSGeometricOptimization()
    {
        const ISSFixture fixture;

        const auto result = optimizeISS(
            fixture,
            makeISSConfig()
        );

        require(
            result.isExhaustiveSearchCompleted(),
            "ISS search incomplete."
        );

        require(
            result.getCandidateCount() == 9,
            "ISS candidate count."
        );

        require(
            result.hasEligibleBaseline(),
            "ISS baseline rejected."
        );

        require(
            result.hasSolution(),
            "ISS solution missing."
        );

        const auto& baseline =
            *result.getBaselineCandidate();

        const auto& best =
            *result.getBestCandidate();

        requireNear(
            baseline.geometricOverlapSeconds,
            14.25, 0.02, "Baseline overlap"
        );

        requireNear(
            best.geometricOverlapSeconds,
            0.0, 1e-9, "Optimized overlap"
        );

        requireNear(
            best.delaySeconds,
            15.0, 1e-9, "Optimal delay"
        );

        requireNear(
            result.getGeometricReductionPercentage().value(),
            100.0, 1e-9, "Geometric reduction"
        );

        require(
            result.hasImprovement(),
            "Expected ISS improvement."
        );

        require(
            !best.brightnessAnalysisPerformed,
            "Unexpected brightness analysis."
        );

        std::cout
            << "       Baseline overlap: "
            << baseline.geometricOverlapSeconds << " s\n"

            << "       Optimized overlap: "
            << best.geometricOverlapSeconds << " s\n"

            << "       Recommended delay: "
            << best.delaySeconds << " s\n"

            << "       Recommended start: "
            << TimeUtils::toISO8601(best.startTime) << '\n'

            << "       Crossing evaluations: "
            << result.totalCrossingEvaluations << '\n'

            << "       Visibility evaluations: "
            << result.totalVisibilityEvaluations << '\n'

            << "       Execution time: "
            << result.executionMilliseconds << " ms\n";
    }

    void testISSBrightnessOptimization()
    {
        const ISSFixture fixture;

        Config config = makeISSConfig();

        config.objective =
            Objective::MinimizeBrightInterference;

        const auto result = optimizeISS(
            fixture,
            config
        );

        require(
            result.hasEligibleBaseline(),
            "Brightness baseline rejected."
        );

        require(
            result.hasSolution(),
            "Brightness solution missing."
        );

        const auto& baseline =
            *result.getBaselineCandidate();

        const auto& best =
            *result.getBestCandidate();

        require(
            baseline.brightnessAnalysisPerformed,
            "Brightness analysis missing."
        );

        requireNear(
            baseline.brightOverlapSeconds,
            0.0, 1e-9, "Baseline bright overlap"
        );

        requireNear(
            best.brightOverlapSeconds,
            0.0, 1e-9, "Best bright overlap"
        );

        requireNear(
            best.delaySeconds,
            0.0, 1e-9, "Unnecessary delay"
        );

        require(
            baseline.brightnessEvaluations == 15,
            "Baseline brightness evaluation count."
        );

        require(
            !result.hasImprovement(),
            "Zero cost baseline cannot improve."
        );

        std::cout
            << "       Baseline geometric overlap: "
            << baseline.geometricOverlapSeconds << " s\n"

            << "       Baseline bright overlap: "
            << baseline.brightOverlapSeconds << " s\n"

            << "       Brightness optimized delay: "
            << best.delaySeconds << " s\n"

            << "       Total brightness evaluations: "
            << result.totalBrightnessEvaluations << '\n';
    }

    void testISSMissingPhotometricProperties()
    {
        ISSFixture fixture;

        fixture.properties.clear();

        Config config = makeISSConfig();

        config.objective =
            Objective::MinimizeBrightInterference;

        const auto result = optimizeISS(
            fixture,
            config
        );

        require(
            !result.hasEligibleBaseline(),
            "Missing properties baseline accepted."
        );

        require(
            result.getBaselineCandidate()->status ==
                Status::IncompleteCoverage,
            "Incorrect missing properties status."
        );

        requireNear(
            result.getBaselineCandidate()
                ->unknownOverlapSeconds,
            14.25, 0.02, "Unknown overlap"
        );

        require(
            result.hasSolution(),
            "Expected non-crossing solution."
        );

        requireNear(
            result.getBestCandidate()->delaySeconds,
            15.0, 1e-9, "Missing properties avoidance"
        );
    }

    void testISSStrategyComparison()
    {
        const ISSFixture fixture;

        Config config = makeISSConfig();

        const auto exhaustive = optimizeISS(
            fixture, config
        );

        config.strategy = Strategy::GreedySearch;

        const auto greedy = optimizeISS(
            fixture, config
        );

        require(
            exhaustive.hasSolution() && greedy.hasSolution(),
            "Strategy solution missing."
        );

        require(
            greedy.getCandidateCount() <
                exhaustive.getCandidateCount(),
            "Greedy did not reduce candidate evaluations."
        );

        requireNear(
            greedy.getBestCandidate()->objectiveCost,
            exhaustive.getBestCandidate()->objectiveCost,
            1e-9, "Strategy objective comparison"
        );

        require(
            exhaustive.totalCrossingEvaluations ==
                greedy.totalCrossingEvaluations,
            "Crossing reuse evaluation mismatch."
        );

        std::cout
            << "       Exhaustive candidates: "
            << exhaustive.getCandidateCount() << '\n'

            << "       Greedy candidates: "
            << greedy.getCandidateCount() << '\n'

            << "       Exhaustive visibility evaluations: "
            << exhaustive.totalVisibilityEvaluations << '\n'

            << "       Greedy visibility evaluations: "
            << greedy.totalVisibilityEvaluations << '\n'

            << "       Exhaustive time: "
            << exhaustive.executionMilliseconds << " ms\n"

            << "       Greedy time: "
            << greedy.executionMilliseconds << " ms\n";
    }
}

// ====================================
// 8. Main Test Runner
// ====================================

int main()
{
    std::cout << std::setprecision(12);

    std::cout
        << "====================================\n"
        << "ORBIT-Lab Observation Optimization Test\n"
        << "====================================\n\n";

    // Configuration: 3
    runTest("Default config", testDefaultConfig);
    runTest("Invalid config", testInvalidConfig);
    runTest("Zero balanced weights", testZeroBalancedWeights);

    // Request: 3
    runTest("Optimization request", testRequest);
    runTest("Invalid request", testInvalidRequest);
    runTest("Session generation", testSessionGeneration);

    // Visibility: 7
    runTest("Fully eligible visibility", testFullyEligibleVisibility);
    runTest("Partial visibility", testPartialVisibility);
    runTest("Dark sky", testDarkSky);
    runTest("Weighted average altitude", testWeightedAverageAltitude);
    runTest("Session visibility", testSessionVisibility);
    runTest("Invalid visibility samples", testInvalidVisibilitySamples);
    runTest("Visibility budget", testVisibilityBudget);

    // Scoring: 8
    runTest("Balanced score", testBalancedScore);
    runTest("Geometric objective", testGeometricObjective);
    runTest("Brightness objective", testBrightnessObjective);
    runTest("Geometric constraint", testGeometricConstraint);
    runTest("Brightness constraint", testBrightnessConstraint);
    runTest("Unknown constraint", testUnknownConstraint);
    runTest("Incomplete coverage penalty", testIncompleteCoveragePenalty);
    runTest("Invalid candidate", testInvalidCandidate);

    // Optimization: 12
    runTest("Exhaustive search", testExhaustiveSearch);
    runTest("Fractional search grid", testFractionalSearchGrid);
    runTest("Single search position", testSingleSearchPosition);
    runTest("Greedy search", testGreedySearch);
    runTest("Rejected baseline", testRejectedBaseline);
    runTest("No solution", testNoSolution);
    runTest("Candidate budget", testCandidateBudget);
    runTest("Optimization visibility budget", testOptimizationVisibilityBudget);
    runTest("Insufficient initial budget", testInsufficientInitialBudget);
    runTest("Candidate ranking", testCandidateRanking);
    runTest("Recommended session", testRecommendedSession);
    runTest("Missing coverage", testMissingCoverage);

    // Integration: 5
    runTest("Real visibility", testRealVisibility);
    runTest("ISS geometric optimization", testISSGeometricOptimization);
    runTest("ISS brightness optimization", testISSBrightnessOptimization);
    runTest("ISS missing photometric properties", testISSMissingPhotometricProperties);
    runTest("ISS strategy comparison", testISSStrategyComparison);

    std::cout
        << "\n====================================\n"

        << "Total tests : " << passed + failed << '\n'
        << "Passed      : " << passed << '\n'
        << "Failed      : " << failed << '\n'

        << "Result      : "
        << (failed == 0 ? "PASS" : "FAIL") << '\n'

        << "====================================\n";

    return failed == 0 ? 0 : 1;
}