#include "astronomy/AstronomyReportGenerator.hpp"
#include "astronomy/AstronomyCSVReportExporter.hpp"
#include "astronomy/AstronomyJSONReportExporter.hpp"
#include "astronomy/AstronomySatelliteStatisticsCalculator.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orbit;

namespace
{
    using Config = AstronomyReportConfig;
    using Report = AstronomyInterferenceReport;
    using Generator = AstronomyReportGenerator;
    using CSV = AstronomyCSVReportExporter;
    using JSON = AstronomyJSONReportExporter;
    using Objective = ObservationOptimizationObjective;
    using Strategy = ObservationOptimizationStrategy;

    // ====================================
    // 1. Test Utilities
    // ====================================

    std::size_t passed = 0;
    std::size_t failed = 0;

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

    void requireContains(
        const std::string& text,
        const std::string& expected
    )
    {
        require(
            text.find(expected) != std::string::npos,
            "Missing output: " + expected
        );
    }

    void requireNotContains(
        const std::string& text,
        const std::string& unexpected
    )
    {
        require(
            text.find(unexpected) == std::string::npos,
            "Unexpected output: " + unexpected
        );
    }

    template<typename Function>
    void requireThrows(Function function)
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
        Function function
    )
    {
        try
        {
            function();

            ++passed;

            std::cout << "[PASS] " << name << '\n';
        }
        catch (const std::exception& exception)
        {
            ++failed;

            std::cerr
                << "[FAIL] " << name
                << " : " << exception.what() << '\n';
        }
    }

    // ====================================
    // 2. ISS Integration Fixture
    // ====================================

    struct ISSFixture
    {
        TimeUtils::TimePoint start =
            TimeUtils::parseISO8601(
                "2026-11-26T10:49:05Z"
            );

        TimeUtils::TimePoint end =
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

        Generator::PropagatorCatalog propagators;
        Generator::PhotometricCatalog properties;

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

        ObservationOptimizationRequest makeRequest() const
        {
            return ObservationOptimizationRequest(
                target.getId(),
                start,
                end,
                20.0,
                0.0,
                1
            );
        }
    };

    Config makeConfig()
    {
        Config config;

        config.reportId = "TEST-REPORT-001";
        config.reportName = "ISS Interference Test";

        auto& optimization = config.optimizationConfig;

        optimization.objective = Objective::Balanced;
        optimization.strategy = Strategy::ExhaustiveSearch;

        optimization.searchStepSeconds = 5.0;
        optimization.visibilityStepSeconds = 5.0;

        optimization.crossingConfig.stepSeconds = 1.0;
        optimization.crossingConfig.maxSubstepSeconds = 1.0;
        optimization.crossingConfig.timeToleranceSeconds = 0.01;

        optimization.brightnessConfig.samplingStepSeconds = 1.0;

        return config;
    }

    Report generateReport(
        const ISSFixture& fixture,
        const Config& config
    )
    {
        const Generator generator(config);

        const AstronomyReportSource source{
            "omm",
            "data/samples/iss.csv",
            "data/samples/astronomical_targets.csv",
            "ISS integration verification"
        };

        return generator.generate(
            fixture.makeRequest(),
            fixture.target,
            fixture.observer,
            fixture.fieldOfView,
            fixture.propagators,
            fixture.properties,
            source
        );
    }

    Report makeReport()
    {
        const ISSFixture fixture;

        return generateReport(
            fixture,
            makeConfig()
        );
    }

    std::string compactJSON(Report report)
    {
        report.config.prettyPrintJSON = false;

        return JSON::toJSON(report);
    }

    // ====================================
    // 3. Configuration Tests
    // ====================================

    void testDefaultConfig()
    {
        const Config config;

        config.validate();

        require(
            std::string(Config::SCHEMA_VERSION) == "1.0.0",
            "Schema version mismatch."
        );

        require(
            config.includeSatelliteStatistics &&
            config.includeExposureStatistics &&
            config.includeCrossingEvents &&
            config.includeInterferenceIntervals &&
            config.includeOptimizationCandidates &&
            config.includeRecommendedSchedule &&
            config.includeQualityWarnings,
            "Default report sections disabled."
        );
    }

    void testInvalidConfig()
    {
        Config config;

        config.reportId = "   ";
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.reportName = "";
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.numericPrecision = 0;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.numericPrecision = 18;
        requireThrows([&]() { config.validate(); });

        config = Config{};
        config.optimizationConfig.searchStepSeconds = 0;
        requireThrows([&]() { config.validate(); });
    }

    void testTargetMismatch()
    {
        const ISSFixture fixture;

        const ObservationOptimizationRequest request(
            "INVALID-TARGET",
            fixture.start,
            fixture.end,
            20, 0, 1
        );

        requireThrows([&]()
        {
            Report report(
                makeConfig(),
                fixture.target,
                fixture.observer,
                fixture.fieldOfView,
                request
            );
        });
    }

    // ====================================
    // 4. Report Generation Tests
    // ====================================

    void testReportMetadata()
    {
        const auto report = makeReport();

        require(
            report.getReportId() == "TEST-REPORT-001",
            "Report ID mismatch."
        );

        require(
            report.target.getId() == "M31",
            "Target ID mismatch."
        );

        require(
            report.source.orbitFormat == "omm",
            "Source format mismatch."
        );

        require(
            report.generatedAt != TimeUtils::TimePoint{},
            "Missing generation timestamp."
        );

        require(
            report.getSatelliteCount() == 1,
            "Satellite count mismatch."
        );

        require(
            report.getAnalyzedSatelliteCount() == 1,
            "Analyzed satellite count mismatch."
        );
    }

    void testCrossingAnalysis()
    {
        const auto report = makeReport();

        require(
            report.getTotalCrossingEventCount() == 1,
            "Crossing event count."
        );

        requireNear(
            report.getRawCrossingDurationSeconds(),
            14.25, 0.02, "Crossing duration"
        );

        require(
            report.getTotalCrossingEvaluations() == 96,
            "Crossing evaluation count."
        );

        require(
            report.optimization.has_value(),
            "Missing optimization."
        );

        require(
            report.getTotalCrossingEvaluations() ==
                report.optimization->totalCrossingEvaluations,
            "Crossing reuse mismatch."
        );
    }

    void testBaselineAnalysis()
    {
        const auto report = makeReport();

        require(
            report.hasBaselineAnalysis(),
            "Missing baseline."
        );

        const auto& baseline = *report.baseline;

        require(
            baseline.isObservationEligible(),
            "Baseline visibility rejected."
        );

        require(
            baseline.hasCompleteCoverage(),
            "Incomplete baseline coverage."
        );

        requireNear(
            baseline.getGeometricOverlapSeconds().value(),
            14.25, 0.02, "Baseline overlap"
        );

        requireNear(
            baseline.getGeometricInterferencePercentage().value(),
            71.25, 0.1, "Baseline interference"
        );

        requireNear(
            baseline.getBrightOverlapSeconds().value(),
            0.0, 1e-9, "Baseline bright overlap"
        );

        requireNear(
            baseline.getTotalExposureSeconds(),
            20.0, 1e-9, "Baseline exposure"
        );
    }

    void testRecommendedAnalysis()
    {
        const auto report = makeReport();

        require(
            report.hasSolution() &&
            report.hasRecommendedAnalysis(),
            "Missing recommended schedule."
        );

        const auto& recommended = *report.recommended;

        require(
            recommended.hasCompleteCoverage(),
            "Recommended coverage incomplete."
        );

        requireNear(
            recommended.getGeometricOverlapSeconds().value(),
            0.0, 1e-9, "Recommended overlap"
        );

        requireNear(
            report.getRecommendedDelaySeconds().value(),
            15.0, 1e-9, "Recommended delay"
        );

        require(
            recommended.session.getStartTime() ==
                TimeUtils::parseISO8601(
                    "2026-11-26T10:49:20Z"
                ),
            "Recommended start mismatch."
        );
    }

    void testOptimizationComparison()
    {
        const auto report = makeReport();

        require(
            report.hasImprovement(),
            "Expected optimization improvement."
        );

        requireNear(
            report.getGeometricReductionSeconds().value(),
            14.25, 0.02, "Geometric reduction"
        );

        requireNear(
            report.getGeometricReductionPercentage().value(),
            100.0, 1e-9, "Geometric reduction percentage"
        );

        requireNear(
            report.getObjectiveImprovementPercentage().value(),
            77.1117179939,
            1e-5,
            "Balanced objective improvement"
        );

        requireNear(
            report.getBrightReductionSeconds().value(),
            0.0, 1e-9, "Bright reduction"
        );
    }

    void testCandidateConsistency()
    {
        const auto report = makeReport();

        require(
            report.optimization &&
            report.baseline &&
            report.recommended,
            "Missing report components."
        );

        const auto& optimization =
            *report.optimization;

        const auto* baseline =
            optimization.getBaselineCandidate();

        const auto* best =
            optimization.getBestCandidate();

        require(
            baseline != nullptr && best != nullptr,
            "Missing candidates."
        );

        require(
            optimization.getCandidateCount() == 9,
            "Candidate count."
        );

        require(
            report.baseline->candidateIndex ==
                baseline->candidateIndex,
            "Baseline candidate index."
        );

        require(
            report.recommended->candidateIndex ==
                best->candidateIndex,
            "Recommended candidate index."
        );

        requireNear(
            report.baseline->getGeometricOverlapSeconds().value(),
            baseline->geometricOverlapSeconds,
            1e-9,
            "Baseline consistency"
        );

        requireNear(
            report.recommended->getGeometricOverlapSeconds().value(),
            best->geometricOverlapSeconds,
            1e-9,
            "Recommended consistency"
        );
    }

    void testIdenticalSchedule()
    {
        const ISSFixture fixture;

        Config config = makeConfig();

        config.optimizationConfig.objective =
            Objective::MinimizeBrightInterference;

        const auto report = generateReport(
            fixture, config
        );

        require(
            report.baseline && report.recommended,
            "Missing schedule."
        );

        require(
            report.baseline->candidateIndex ==
                report.recommended->candidateIndex,
            "Expected identical schedule."
        );

        requireNear(
            report.getRecommendedDelaySeconds().value(),
            0.0, 1e-9, "Unexpected delay"
        );

        require(
            !report.hasImprovement(),
            "Unexpected improvement."
        );
    }

    void testGeometricOnlyReport()
    {
        const ISSFixture fixture;

        Config config = makeConfig();

        config.optimizationConfig.objective =
            Objective::MinimizeGeometricInterference;

        const auto report = generateReport(
            fixture, config
        );

        require(
            report.baseline && report.recommended,
            "Missing geometric report."
        );

        require(
            !report.baseline->hasBrightnessAnalysis() &&
            !report.recommended->hasBrightnessAnalysis(),
            "Unexpected brightness analysis."
        );

        require(
            !report.getBrightReductionSeconds().has_value(),
            "Unevaluated brightness must be null."
        );

        requireContains(
            compactJSON(report),
            "\"brightOverlapSeconds\":null"
        );
    }

    void testNoEligibleSolution()
    {
        const ISSFixture fixture;

        Config config = makeConfig();

        config.optimizationConfig.minimumTargetAltitudeDeg =
            89.0;

        const auto report = generateReport(
            fixture, config
        );

        require(
            report.hasBaselineAnalysis(),
            "Baseline visibility report missing."
        );

        require(
            !report.hasSolution() &&
            !report.hasRecommendedAnalysis(),
            "Unexpected eligible solution."
        );

        require(
            !report.baseline->isObservationEligible(),
            "Unexpected baseline eligibility."
        );

        require(
            !report.baseline->hasGeometricAnalysis(),
            "Rejected baseline geometry should be unavailable."
        );

        const auto json = compactJSON(report);

        requireContains(json, "\"recommended\":null");
        requireContains(json, "\"recommendedSchedule\":null");
        requireContains(json, "\"solutionFound\":false");
        requireContains(json, "\"objectiveCost\":null");
    }

    void testUnevaluatedBaseline()
    {
        const ISSFixture fixture;

        Config config = makeConfig();

        config.optimizationConfig.maxVisibilityEvaluations = 1;

        const auto report = generateReport(
            fixture, config
        );

        require(
            report.optimization.has_value(),
            "Missing optimization result."
        );

        require(
            report.optimization->getCandidateCount() == 0,
            "Unexpected evaluated candidates."
        );

        require(
            !report.hasBaselineAnalysis() &&
            !report.hasRecommendedAnalysis(),
            "Unexpected session analysis."
        );

        require(
            report.optimization->stoppedEarly,
            "Expected early stop."
        );
    }

    void testMissingPhotometricProperties()
    {
        ISSFixture fixture;

        fixture.properties.clear();

        const auto report = generateReport(
            fixture,
            makeConfig()
        );

        require(
            report.baseline && report.recommended,
            "Missing report sessions."
        );

        require(
            !report.baseline->hasCompleteCoverage(),
            "Missing properties coverage accepted."
        );

        requireNear(
            report.baseline->getUnknownOverlapSeconds().value(),
            14.25, 0.02, "Unknown overlap"
        );

        requireNear(
            report.recommended->getUnknownOverlapSeconds().value(),
            0.0, 1e-9, "Recommended unknown overlap"
        );

        require(
            report.hasQualityWarnings(),
            "Missing quality warnings."
        );
    }

    void testEmptyPropagatorCatalog()
    {
        ISSFixture fixture;

        fixture.propagators.clear();

        requireThrows([&]()
        {
            generateReport(fixture, makeConfig());
        });
    }

    void testCandidateLimit()
    {
        const ISSFixture fixture;

        Config config = makeConfig();

        config.optimizationConfig.maxCandidates = 2;

        const auto report = generateReport(
            fixture, config
        );

        require(
            report.optimization->candidateLimitReached,
            "Candidate limit not reported."
        );

        require(
            report.optimization->getCandidateCount() == 2,
            "Candidate count mismatch."
        );

        require(
            !report.optimization->searchCompleted,
            "Unexpected full search completion."
        );

        requireContains(
            compactJSON(report),
            "\"candidateLimitReached\":true"
        );
    }

    void testGreedyReport()
    {
        const ISSFixture fixture;

        Config config = makeConfig();

        config.optimizationConfig.objective =
            Objective::MinimizeGeometricInterference;

        config.optimizationConfig.strategy =
            Strategy::GreedySearch;

        const auto report = generateReport(
            fixture, config
        );

        require(
            report.optimization->getCandidateCount() == 5,
            "Greedy candidate count."
        );

        require(
            report.optimization->stoppedEarly,
            "Greedy early stop missing."
        );

        requireNear(
            report.recommended->getGeometricOverlapSeconds().value(),
            0.0, 1e-9, "Greedy overlap"
        );

        requireContains(
            compactJSON(report),
            "Greedy search may miss better later schedules."
        );
    }

        // ====================================
    // 5. Satellite Statistics Tests
    // ====================================

    void testBaselineSatelliteStatistics()
    {
        const auto report = makeReport();

        require(
            report.baselineSatelliteStatistics.size() == 1,
            "Baseline satellite count."
        );

        const auto& satellite =
            report.baselineSatelliteStatistics.front();

        require(
            satellite.noradId == 25544,
            "NORAD ID mismatch."
        );

        require(
            satellite.crossingEventCount == 1,
            "Crossing event count."
        );

        require(
            satellite.geometricAffectedExposureCount == 1,
            "Affected exposure count."
        );

        requireNear(
            satellite.geometricOverlapSeconds,
            14.25, 0.02, "Satellite overlap"
        );

        requireNear(
            satellite.brightOverlapSeconds.value(),
            0.0, 1e-9, "Satellite bright overlap"
        );

        require(
            satellite.geometricCoverageComplete,
            "Satellite coverage incomplete."
        );
    }

    void testRecommendedSatelliteStatistics()
    {
        const auto report = makeReport();

        require(
            report.recommendedSatelliteStatistics.size() == 1,
            "Recommended satellite count."
        );

        const auto& satellite =
            report.recommendedSatelliteStatistics.front();

        require(
            satellite.crossingEventCount == 1,
            "Full-window crossing count changed."
        );

        require(
            satellite.interferenceIntervalCount == 0,
            "Unexpected interference interval."
        );

        require(
            satellite.geometricAffectedExposureCount == 0,
            "Unexpected affected exposure."
        );

        requireNear(
            satellite.geometricOverlapSeconds,
            0.0, 1e-9, "Recommended satellite overlap"
        );
    }

    void testUnknownSatelliteInterference()
    {
        ISSFixture fixture;

        fixture.properties.clear();

        const auto report = generateReport(
            fixture, makeConfig()
        );

        const auto& satellite =
            report.baselineSatelliteStatistics.front();

        require(
            satellite.hasUnknownInterference(),
            "Missing unknown interference."
        );

        requireNear(
            satellite.unknownOverlapSeconds.value(),
            14.25, 0.02, "Satellite unknown duration"
        );

        require(
            satellite.qualityWarnings,
            "Missing satellite warning."
        );
    }

    void testInvalidSatelliteIds()
    {
        const auto report = makeReport();

        requireThrows([&]()
        {
            AstronomySatelliteStatisticsCalculator::calculate(
                {25544, 25544},
                report.crossingAnalyses,
                *report.baseline
            );
        });

        requireThrows([&]()
        {
            AstronomySatelliteStatisticsCalculator::calculate(
                {-1},
                report.crossingAnalyses,
                *report.baseline
            );
        });

        requireThrows([&]()
        {
            AstronomySatelliteStatisticsCalculator::calculate(
                {12345},
                report.crossingAnalyses,
                *report.baseline
            );
        });
    }

    void testSatelliteSorting()
    {
        AstronomySatelliteStatistics a;
        AstronomySatelliteStatistics b;
        AstronomySatelliteStatistics c;

        a.noradId = 100;
        b.noradId = 200;
        c.noradId = 300;

        a.geometricAnalysisPerformed = true;
        b.geometricAnalysisPerformed = true;
        c.geometricAnalysisPerformed = true;

        a.geometricOverlapSeconds = 5;
        b.geometricOverlapSeconds = 10;
        c.geometricOverlapSeconds = 5;

        a.brightOverlapSeconds = 2.0;
        b.brightOverlapSeconds = 1.0;
        c.brightOverlapSeconds = std::nullopt;

        std::vector<AstronomySatelliteStatistics>
            statistics{c, a, b};

        AstronomySatelliteStatisticsCalculator::
            sortByGeometricInterference(statistics);

        require(
            statistics[0].noradId == 200 &&
            statistics[1].noradId == 100 &&
            statistics[2].noradId == 300,
            "Incorrect geometric sorting."
        );

        AstronomySatelliteStatisticsCalculator::
            sortByBrightInterference(statistics);

        require(
            statistics[0].noradId == 100 &&
            statistics[1].noradId == 200 &&
            statistics[2].noradId == 300,
            "Incorrect brightness sorting."
        );
    }

    // ====================================
    // 6. CSV Export Tests
    // ====================================

    void testCSVSummary()
    {
        const auto report = makeReport();

        std::ostringstream output;

        CSV::writeSummary(report, output);

        const auto csv = output.str();

        requireContains(
            csv, "section,metric,value\r\n"
        );

        requireContains(
            csv, "report,schema_version,1.0.0"
        );

        requireContains(
            csv, "baseline,geometric_overlap_seconds,14.25"
        );

        requireContains(
            csv, "recommended,geometric_overlap_seconds,0"
        );

        requireContains(
            csv, "comparison,geometric_reduction_percent,100"
        );

        requireContains(
            csv, "comparison,recommended_delay_seconds,15"
        );

        requireContains(
            csv, "optimization,solution_found,true"
        );
    }

    void testCSVStatistics()
    {
        const auto report = makeReport();

        std::ostringstream satellites;
        std::ostringstream exposures;
        std::ostringstream candidates;
        std::ostringstream schedule;

        CSV::writeSatelliteStatistics(report, satellites);
        CSV::writeExposureStatistics(report, exposures);
        CSV::writeOptimizationCandidates(report, candidates);
        CSV::writeRecommendedSchedule(report, schedule);

        requireContains(
            satellites.str(),
            "baseline,25544,"
        );

        requireContains(
            satellites.str(),
            "recommended,25544,"
        );

        requireContains(
            exposures.str(),
            "baseline,EXP-1,M31,"
        );

        requireContains(
            exposures.str(),
            "recommended,EXP-1,M31,"
        );

        requireContains(
            candidates.str(),
            "candidate_index,rank,"
        );

        requireContains(
            schedule.str(),
            "0,EXP-1,M31,2026-11-26T10:49:20"
        );
    }

    void testCSVIntervals()
    {
        const auto report = makeReport();

        std::ostringstream crossings;
        std::ostringstream intervals;

        CSV::writeCrossingEvents(report, crossings);
        CSV::writeInterferenceIntervals(report, intervals);

        requireContains(
            crossings.str(),
            "25544,NORAD-25544,M31,"
        );

        requireContains(
            intervals.str(),
            "baseline,EXP-1,M31,25544,geometric,satellite,"
        );

        requireContains(
            intervals.str(),
            "baseline,EXP-1,M31,,geometric,merged,"
        );

        requireNotContains(
            intervals.str(),
            "recommended,EXP-1,M31,25544,geometric,satellite,"
        );
    }

    void testCSVEscaping()
    {
        auto report = makeReport();

        report.config.reportName =
            "Test, \"Quoted\" Report\nSecond Line";

        std::ostringstream output;

        CSV::writeSummary(report, output);

        requireContains(
            output.str(),
            "\"Test, \"\"Quoted\"\" Report\nSecond Line\""
        );
    }

    void testCSVDisabledSections()
    {
        auto report = makeReport();

        report.config.includeSatelliteStatistics = false;
        report.config.includeExposureStatistics = false;
        report.config.includeCrossingEvents = false;
        report.config.includeInterferenceIntervals = false;
        report.config.includeOptimizationCandidates = false;
        report.config.includeRecommendedSchedule = false;
        report.config.includeQualityWarnings = false;

        const auto requireHeaderOnly =
            [&](auto writer)
            {
                std::ostringstream output;

                writer(report, output);

                const auto csv = output.str();

                require(
                    std::count(
                        csv.begin(),
                        csv.end(),
                        '\n'
                    ) == 1,
                    "Disabled CSV must contain header only."
                );
            };

        requireHeaderOnly(CSV::writeSatelliteStatistics);
        requireHeaderOnly(CSV::writeExposureStatistics);
        requireHeaderOnly(CSV::writeCrossingEvents);
        requireHeaderOnly(CSV::writeInterferenceIntervals);
        requireHeaderOnly(CSV::writeOptimizationCandidates);
        requireHeaderOnly(CSV::writeRecommendedSchedule);
        requireHeaderOnly(CSV::writeQualityWarnings);
    }

    // ====================================
    // 7. JSON Export Tests
    // ====================================

    void testJSONStructure()
    {
        const auto report = makeReport();

        const auto json = compactJSON(report);

        require(!json.empty(), "Empty JSON.");

        require(
            json.front() == '{' &&
            json.back() == '}',
            "Invalid root JSON object."
        );

        const std::vector<std::string> keys{
            "schemaVersion",
            "reportId",
            "reportName",
            "generatedAtUtc",
            "source",
            "target",
            "observer",
            "expectedSatelliteIds",
            "request",
            "configuration",
            "crossingAnalysis",
            "baseline",
            "recommended",
            "optimization",
            "comparison",
            "recommendedSchedule",
            "performance",
            "quality"
        };

        for (const auto& key : keys)
        {
            requireContains(
                json,
                "\"" + key + "\":"
            );
        }
    }

    void testJSONValues()
    {
        const auto report = makeReport();

        const auto json = compactJSON(report);

        requireContains(
            json,
            "\"schemaVersion\":\"1.0.0\""
        );

        requireContains(
            json,
            "\"expectedSatelliteIds\":[25544]"
        );

        requireContains(
            json,
            "\"geometricOverlapSeconds\":14.25"
        );

        requireContains(
            json,
            "\"geometricReductionPercentage\":100"
        );

        requireContains(
            json,
            "\"recommendedDelaySeconds\":15"
        );

        requireContains(
            json,
            "\"evaluatedCandidates\":9"
        );

        requireContains(
            json,
            "\"solutionFound\":true"
        );

        requireContains(
            json,
            "\"bestCandidateIndex\":3"
        );
    }

    void testJSONEscaping()
    {
        auto report = makeReport();

        report.config.reportName =
            "Quote: \" Backslash: \\ Newline:\nTab:\t";

        report.source.description =
            std::string("Control:") + char(1);

        const auto json = compactJSON(report);

        requireContains(json, "\\\"");
        requireContains(json, "\\\\");
        requireContains(json, "\\n");
        requireContains(json, "\\t");
        requireContains(json, "\\u0001");

        requireNotContains(
            json,
            std::string(1, char(1))
        );
    }

    void testJSONPrettyPrint()
    {
        auto report = makeReport();

        report.config.prettyPrintJSON = true;

        const auto pretty = JSON::toJSON(report);

        report.config.prettyPrintJSON = false;

        const auto compact = JSON::toJSON(report);

        require(
            pretty.size() > compact.size(),
            "Pretty output should be larger."
        );

        requireContains(
            pretty,
            "\n  \"schemaVersion\": \"1.0.0\""
        );

        requireNotContains(compact, "\n");

        // 비유한 수치는 JSON null로 출력
        report.executionMilliseconds =
            std::numeric_limits<double>::infinity();

        const auto nonFinite = JSON::toJSON(report);

        requireContains(
            nonFinite,
            "\"executionMilliseconds\":null"
        );
    }

    void testJSONDisabledSections()
    {
        auto report = makeReport();

        report.config.includeSatelliteStatistics = false;
        report.config.includeExposureStatistics = false;
        report.config.includeCrossingEvents = false;
        report.config.includeInterferenceIntervals = false;
        report.config.includeOptimizationCandidates = false;
        report.config.includeRecommendedSchedule = false;
        report.config.includeQualityWarnings = false;

        const auto json = compactJSON(report);

        requireNotContains(
            json, "\"satelliteStatistics\":"
        );

        requireNotContains(
            json, "\"exposures\":"
        );

        requireNotContains(
            json, "\"events\":"
        );

        requireNotContains(
            json, "\"candidates\":"
        );

        requireNotContains(
            json, "\"recommendedSchedule\":"
        );

        requireNotContains(
            json, "\"warnings\":"
        );

        // 상세 항목을 제외해도 요약 결과는 유지한다.
        requireContains(
            json, "\"comparison\":"
        );

        requireContains(
            json, "\"baseline\":"
        );

        requireContains(
            json, "\"recommended\":"
        );
    }

    // ====================================
    // 8. File Export Tests
    // ====================================

    struct TemporaryDirectory
    {
        std::filesystem::path path;

        TemporaryDirectory()
        {
            const auto ticks =
                std::chrono::steady_clock::now()
                    .time_since_epoch().count();

            const auto root =
                std::filesystem::temp_directory_path();

            for (int i = 0; i < 100; ++i)
            {
                const auto candidate = root /
                    (
                        "orbit_astronomy_test_" +
                        std::to_string(ticks) + "_" +
                        std::to_string(i)
                    );

                if (std::filesystem::create_directory(candidate))
                {
                    path = candidate;
                    return;
                }
            }

            throw std::runtime_error(
                "Cannot create test directory."
            );
        }

        TemporaryDirectory(const TemporaryDirectory&) = delete;

        TemporaryDirectory& operator=(
            const TemporaryDirectory&
        ) = delete;

        ~TemporaryDirectory()
        {
            if (!path.empty())
            {
                std::error_code error;

                std::filesystem::remove_all(path, error);
            }
        }
    };

    std::string readFile(
        const std::filesystem::path& path
    )
    {
        std::ifstream input(
            path,
            std::ios::binary
        );

        require(
            input.is_open(),
            "Cannot open exported file."
        );

        return std::string(
            std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()
        );
    }

    void testCSVFileExport()
    {
        const auto report = makeReport();

        const TemporaryDirectory directory;

        const auto outputPath =
            directory.path / "csv";

        CSV::exportToDirectory(
            report,
            outputPath
        );

        const std::vector<std::string> files{
            "summary.csv",
            "satellite_statistics.csv",
            "exposure_statistics.csv",
            "crossing_events.csv",
            "interference_intervals.csv",
            "optimization_candidates.csv",
            "recommended_schedule.csv",
            "quality_warnings.csv"
        };

        for (const auto& filename : files)
        {
            const auto path = outputPath / filename;

            require(
                std::filesystem::is_regular_file(path),
                "Missing CSV file: " + filename
            );

            require(
                std::filesystem::file_size(path) > 0,
                "Empty CSV file: " + filename
            );
        }

        requireContains(
            readFile(outputPath / "summary.csv"),
            "comparison,recommended_delay_seconds,15"
        );
    }

    void testJSONFileExport()
    {
        const auto report = makeReport();

        const TemporaryDirectory directory;

        const auto path =
            directory.path /
            "json" /
            "astronomy_report.json";

        JSON::exportToFile(
            report,
            path
        );

        require(
            std::filesystem::is_regular_file(path),
            "JSON file missing."
        );

        require(
            readFile(path) == JSON::toJSON(report),
            "JSON file content mismatch."
        );

        requireThrows([&]()
        {
            JSON::exportToFile(
                report,
                std::filesystem::path{}
            );
        });

        requireThrows([&]()
        {
            CSV::exportToDirectory(
                report,
                std::filesystem::path{}
            );
        });
    }
}

// ====================================
// 9. Main Test Runner
// ====================================

int main()
{
    std::cout << std::setprecision(12);

    std::cout
        << "====================================\n"
        << "ORBIT-Lab Astronomy Report Test\n"
        << "====================================\n\n";

    // Configuration: 3
    runTest("Default config", testDefaultConfig);
    runTest("Invalid config", testInvalidConfig);
    runTest("Target mismatch", testTargetMismatch);

    // Report Generation: 14
    runTest("Report metadata", testReportMetadata);
    runTest("Crossing analysis", testCrossingAnalysis);
    runTest("Baseline analysis", testBaselineAnalysis);
    runTest("Recommended analysis", testRecommendedAnalysis);
    runTest("Optimization comparison", testOptimizationComparison);
    runTest("Candidate consistency", testCandidateConsistency);
    runTest("Identical schedule", testIdenticalSchedule);
    runTest("Geometric only report", testGeometricOnlyReport);
    runTest("No eligible solution", testNoEligibleSolution);
    runTest("Unevaluated baseline", testUnevaluatedBaseline);
    runTest("Missing photometric properties", testMissingPhotometricProperties);
    runTest("Empty propagator catalog", testEmptyPropagatorCatalog);
    runTest("Candidate limit", testCandidateLimit);
    runTest("Greedy report", testGreedyReport);

    // Satellite Statistics: 5
    runTest("Baseline satellite statistics", testBaselineSatelliteStatistics);
    runTest("Recommended satellite statistics", testRecommendedSatelliteStatistics);
    runTest("Unknown satellite interference", testUnknownSatelliteInterference);
    runTest("Invalid satellite IDs", testInvalidSatelliteIds);
    runTest("Satellite sorting", testSatelliteSorting);

    // CSV Export: 5
    runTest("CSV summary", testCSVSummary);
    runTest("CSV statistics", testCSVStatistics);
    runTest("CSV intervals", testCSVIntervals);
    runTest("CSV escaping", testCSVEscaping);
    runTest("CSV disabled sections", testCSVDisabledSections);

    // JSON Export: 5
    runTest("JSON structure", testJSONStructure);
    runTest("JSON values", testJSONValues);
    runTest("JSON escaping", testJSONEscaping);
    runTest("JSON pretty print", testJSONPrettyPrint);
    runTest("JSON disabled sections", testJSONDisabledSections);

    // File Export: 2
    runTest("CSV file export", testCSVFileExport);
    runTest("JSON file export", testJSONFileExport);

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