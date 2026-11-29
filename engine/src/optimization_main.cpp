#include "astronomy/ObservationScheduleOptimizer.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

using namespace orbit;

namespace
{
    using Optimizer = ObservationScheduleOptimizer;
    using Config = ObservationOptimizationConfig;
    using Result = ObservationOptimizationResult;
    using Candidate = ObservationScheduleCandidate;
    using Objective = ObservationOptimizationObjective;
    using Strategy = ObservationOptimizationStrategy;
    using Scorer = ObservationScheduleScorer;

    // 1. CLI 사용 방법
    void printUsage()
    {
        std::cout
            << "ORBIT-Lab Observation Optimization Engine\n\n"

            << "Usage:\n\n"

            << "optimization_engine "
            << "<omm|tle> <orbitFile> <indices> "
            << "<targetCatalog> <targetId> "
            << "<earliestUTC> <latestUTC> "
            << "<exposureSeconds> <gapSeconds> <count> "
            << "<latitude> <longitude> <altitudeKm> "
            << "<areaM2> <reflectance> "
            << "<geometric|brightness|balanced> "
            << "<exhaustive|greedy> "
            << "circular <diameter> "
            << "[searchStep] [visibilityStep] "
            << "[crossingStep] [brightnessStep] "
            << "[PA] [requireDarkSky:0|1] "
            << "[limitingMagnitude] [maxCandidates]\n\n"

            << "Rectangular FOV: replace circular <diameter> "
            << "with rectangular <width> <height>.\n\n"

            << "Indices: zero-based, comma-separated.\n"
            << "Default search step: 10 seconds.\n"
            << "Default visibility step: 10 seconds.\n"
            << "Default crossing step: 1 second.\n"
            << "Default brightness step: 1 second.\n"
            << "Default position angle: 0 degrees.\n"
            << "Default dark sky requirement: YES.\n"
            << "Default limiting magnitude: 8.0.\n"
            << "Default maximum candidates: 10000.\n"
            << "Photometric properties are assumed.\n";
    }

    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    // 2. 입력값 파싱
    double parseDouble(
        const std::string& text,
        const std::string& name
    )
    {
        std::size_t processed = 0;

        const double value =
            std::stod(text, &processed);

        if (processed != text.size() ||
            !std::isfinite(value))
        {
            throw std::invalid_argument(
                "Invalid numeric argument: " + name
            );
        }

        return value;
    }

    std::size_t parseUnsigned(
        const std::string& text,
        const std::string& name
    )
    {
        if (text.empty() ||
            text.find_first_not_of("0123456789") !=
                std::string::npos)
        {
            throw std::invalid_argument(
                "Invalid unsigned integer: " + name
            );
        }

        const auto value = std::stoull(text);

        if (value > std::numeric_limits<std::size_t>::max())
        {
            throw std::out_of_range(
                "Integer out of range: " + name
            );
        }

        return static_cast<std::size_t>(value);
    }

    bool parseBool(const std::string& text)
    {
        if (text == "0") return false;
        if (text == "1") return true;

        throw std::invalid_argument(
            "Boolean argument must be 0 or 1."
        );
    }

    std::vector<std::size_t> parseIndices(
        const std::string& text
    )
    {
        if (text.empty() ||
            text.front() == ',' ||
            text.back() == ',')
        {
            throw std::invalid_argument(
                "Invalid satellite index list."
            );
        }

        std::istringstream stream(text);
        std::string token;

        std::set<std::size_t> unique;
        std::vector<std::size_t> indices;

        while (std::getline(stream, token, ','))
        {
            const auto index =
                parseUnsigned(token, "satellite index");

            if (!unique.insert(index).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite index."
                );
            }

            indices.push_back(index);
        }

        return indices;
    }

    Objective parseObjective(const std::string& text)
    {
        if (text == "geometric")
        {
            return Objective::
                MinimizeGeometricInterference;
        }

        if (text == "brightness")
        {
            return Objective::
                MinimizeBrightInterference;
        }

        if (text == "balanced")
        {
            return Objective::Balanced;
        }

        throw std::invalid_argument(
            "Invalid optimization objective."
        );
    }

    Strategy parseStrategy(const std::string& text)
    {
        if (text == "exhaustive")
        {
            return Strategy::ExhaustiveSearch;
        }

        if (text == "greedy")
        {
            return Strategy::GreedySearch;
        }

        throw std::invalid_argument(
            "Invalid optimization strategy."
        );
    }

    // 3. 위성 카탈로그 구성
    struct SelectedSatellites
    {
        Optimizer::PropagatorCatalog propagators;
        Optimizer::PhotometricCatalog properties;
    };

    template<typename Record>
    SelectedSatellites initializeSatellites(
        const std::vector<Record>& records,
        const std::vector<std::size_t>& indices,
        double areaM2,
        double reflectance
    )
    {
        SelectedSatellites result;

        for (const auto index : indices)
        {
            if (index >= records.size())
            {
                throw std::out_of_range(
                    "Satellite index out of range."
                );
            }

            SGP4Propagator propagator;
            propagator.initialize(records[index]);

            const auto state = propagator.propagate(
                propagator.getEpoch()
            );

            const int noradId = state.noradId;

            if (!result.propagators.emplace(
                noradId, std::move(propagator)
            ).second)
            {
                throw std::invalid_argument(
                    "Duplicate NORAD ID."
                );
            }

            result.properties.try_emplace(
                noradId,
                noradId,
                areaM2,
                reflectance,
                PhotometricPropertySource::Assumed
            );
        }

        return result;
    }

    SelectedSatellites loadSatellites(
        const std::string& format,
        const std::string& path,
        const std::vector<std::size_t>& indices,
        double areaM2,
        double reflectance
    )
    {
        if (format == "omm")
        {
            return initializeSatellites(
                OMMParser::loadFromFile(path),
                indices,
                areaM2,
                reflectance
            );
        }

        if (format == "tle")
        {
            return initializeSatellites(
                TLEParser::loadFromFile(path),
                indices,
                areaM2,
                reflectance
            );
        }

        throw std::invalid_argument(
            "Orbit format must be omm or tle."
        );
    }

    // 4. 선택적 수치 출력
    void printOptional(
        const std::optional<double>& value
    )
    {
        if (value)
        {
            std::cout << *value;
        }
        else
        {
            std::cout << "N/A";
        }
    }

    // 5. 최적화 요청 출력
    void printRequest(
        const ObservationOptimizationRequest& request,
        const Config& config,
        std::size_t satelliteCount
    )
    {
        std::cout
            << "====================================\n"
            << "ORBIT-Lab Observation Optimization\n"
            << "====================================\n"

            << "Target ID            : "
            << request.getTargetId() << '\n'

            << "Satellite count      : "
            << satelliteCount << '\n'

            << "Earliest start UTC   : "
            << TimeUtils::toISO8601(
                request.getEarliestStartTime()
            ) << '\n'

            << "Latest end UTC       : "
            << TimeUtils::toISO8601(
                request.getLatestEndTime()
            ) << '\n'

            << "Latest start UTC     : "
            << TimeUtils::toISO8601(
                request.getLatestStartTime()
            ) << '\n'

            << "Search window        : "
            << request.getSearchWindowSeconds() << " s\n"

            << "Required session     : "
            << request.getRequiredSessionSeconds() << " s\n"

            << "Total exposure       : "
            << request.getTotalExposureSeconds() << " s\n"

            << "Exposure count       : "
            << request.getExposureCount() << '\n'

            << "Exposure duration    : "
            << request.getExposureSeconds() << " s\n"

            << "Exposure gap         : "
            << request.getGapSeconds() << " s\n"

            << "Maximum delay        : "
            << request.getMaximumDelaySeconds() << " s\n"

            << "Position angle       : "
            << request.getPositionAngleDeg() << " deg\n"

            << "Objective            : "
            << Scorer::objectiveToString(config.objective)
            << '\n'

            << "Strategy             : "
            << Optimizer::strategyToString(config.strategy)
            << '\n'

            << "Search step          : "
            << config.searchStepSeconds << " s\n"

            << "Visibility step      : "
            << config.visibilityStepSeconds << " s\n"

            << "Crossing step        : "
            << config.crossingConfig.getEffectiveStepSeconds()
            << " s\n"

            << "Brightness step      : "
            << config.brightnessConfig.samplingStepSeconds
            << " s\n"

            << "Minimum target alt   : "
            << config.minimumTargetAltitudeDeg << " deg\n"

            << "Maximum solar alt    : "
            << config.maximumSolarAltitudeDeg << " deg\n"

            << "Require dark sky     : "
            << yesNo(config.requireDarkSky) << '\n'

            << "Require coverage     : "
            << yesNo(config.requireCompleteCoverage) << '\n'

            << "Limiting magnitude   : "
            << config.brightnessConfig.brightnessConfig
                .limitingMagnitude << '\n'

            << "Maximum candidates   : "
            << config.maxCandidates << '\n';
    }

    // 6. 개별 후보 출력
    void printCandidate(
        const std::string& title,
        const Candidate* candidate
    )
    {
        std::cout
            << "\n------------------------------------\n"
            << title << '\n'
            << "------------------------------------\n";

        if (candidate == nullptr)
        {
            std::cout << "N/A\n";
            return;
        }

        std::cout
            << "Candidate index      : "
            << candidate->candidateIndex << '\n'

            << "Rank                 : "
            << candidate->rank << '\n'

            << "Start UTC            : "
            << TimeUtils::toISO8601(candidate->startTime)
            << '\n'

            << "End UTC              : "
            << TimeUtils::toISO8601(candidate->endTime)
            << '\n'

            << "Delay                : "
            << candidate->delaySeconds << " s\n"

            << "Exposure duration    : "
            << candidate->totalExposureSeconds << " s\n"

            << "Minimum target alt   : "
            << candidate->minimumTargetAltitudeDeg << " deg\n"

            << "Maximum target alt   : "
            << candidate->maximumTargetAltitudeDeg << " deg\n"

            << "Average target alt   : "
            << candidate->averageTargetAltitudeDeg << " deg\n"

            << "Maximum solar alt    : "
            << candidate->maximumSolarAltitudeDeg << " deg\n"

            << "Target visible       : "
            << yesNo(candidate->targetVisibilitySatisfied)
            << '\n'

            << "Dark sky satisfied   : "
            << yesNo(candidate->darkSkySatisfied) << '\n'

            << "Geometry evaluated   : "
            << yesNo(candidate->geometricAnalysisPerformed)
            << '\n'

            << "Geometric overlap    : ";

        if (candidate->geometricAnalysisPerformed)
        {
            std::cout
                << candidate->geometricOverlapSeconds
                << " s";
        }
        else
        {
            std::cout << "N/A";
        }

        std::cout << "\nGeometric interference: ";

        if (candidate->geometricAnalysisPerformed)
        {
            std::cout
                << candidate->getGeometricInterferencePercentage()
                << "%";
        }
        else
        {
            std::cout << "N/A";
        }

        std::cout
            << "\nBrightness evaluated : "
            << yesNo(candidate->brightnessAnalysisPerformed)

            << "\nBright overlap       : ";

        if (candidate->brightnessAnalysisPerformed)
        {
            std::cout
                << candidate->brightOverlapSeconds << " s"

                << "\nBright interference  : "
                << candidate->getBrightInterferencePercentage()
                << "%"

                << "\nUnknown overlap      : "
                << candidate->unknownOverlapSeconds << " s";
        }
        else
        {
            std::cout
                << "N/A"
                << "\nBright interference  : N/A"
                << "\nUnknown overlap      : N/A";
        }

        std::cout << "\nBrightest magnitude  : ";

        printOptional(candidate->brightestMagnitude);

        std::cout
            << "\nComplete coverage    : "
            << yesNo(candidate->hasCompleteCoverage())

            << "\nQuality warnings     : "
            << yesNo(candidate->hasQualityWarnings())

            << "\nVisibility evaluations: "
            << candidate->visibilityEvaluations

            << "\nBrightness evaluations: "
            << candidate->brightnessEvaluations

            << "\nStatus               : "
            << Scorer::statusToString(candidate->status)

            << "\nObjective cost       : "
            << candidate->objectiveCost

            << "\nEvaluation time      : "
            << candidate->evaluationMilliseconds
            << " ms\n";
    }

    // 7. 상위 후보 순위 출력
    void printRanking(const Result& result)
    {
        const auto ranked =
            result.getRankedCandidates();

        std::cout
            << "\n====================================\n"
            << "Top 10 Observation Candidates\n"
            << "====================================\n";

        if (ranked.empty())
        {
            std::cout << "No eligible candidates.\n";
            return;
        }

        const auto count = std::min(
            ranked.size(),
            static_cast<std::size_t>(10)
        );

        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& candidate = ranked[i];

            std::cout
                << "#" << candidate.rank

                << " | "
                << TimeUtils::toISO8601(candidate.startTime)

                << " | Delay: "
                << candidate.delaySeconds << " s"

                << " | Geometric: "
                << candidate.geometricOverlapSeconds << " s"

                << " | Bright: ";

            if (candidate.brightnessAnalysisPerformed)
            {
                std::cout
                    << candidate.brightOverlapSeconds
                    << " s";
            }
            else
            {
                std::cout << "N/A";
            }

            std::cout
                << " | Cost: "
                << candidate.objectiveCost << '\n';
        }
    }

    // 8. 최적화 전후 개선량
    void printComparison(const Result& result)
    {
        std::cout
            << "\n====================================\n"
            << "Optimization Comparison\n"
            << "====================================\n"

            << "Improved             : "
            << yesNo(result.hasImprovement())

            << "\nObjective reduction  : ";

        printOptional(
            result.getObjectiveCostReduction()
        );

        std::cout << "\nObjective improvement (%): ";

        printOptional(
            result.getObjectiveImprovementPercentage()
        );

        std::cout << "\nGeometric reduction (s): ";

        printOptional(
            result.getGeometricOverlapReductionSeconds()
        );

        std::cout << "\nGeometric reduction (%): ";

        printOptional(
            result.getGeometricReductionPercentage()
        );

        std::cout << "\nBright reduction (s) : ";

        printOptional(
            result.getBrightOverlapReductionSeconds()
        );

        std::cout << "\nBright reduction (%) : ";

        printOptional(
            result.getBrightReductionPercentage()
        );

        std::cout << "\nAltitude improvement (deg): ";

        printOptional(
            result.getTargetAltitudeImprovementDeg()
        );

        std::cout << "\nRecommended delay (s): ";

        printOptional(
            result.getRecommendedDelaySeconds()
        );

        std::cout << '\n';
    }

    // 9. 추천 관측 스케줄
    void printSchedule(
        const Result& result,
        const ObservationOptimizationRequest& request
    )
    {
        std::cout
            << "\n====================================\n"
            << "Recommended Observation Schedule\n"
            << "====================================\n";

        const auto session =
            result.createRecommendedSession(request);

        if (!session)
        {
            std::cout << "No recommended schedule.\n";
            return;
        }

        for (const auto& exposure : session->getExposures())
        {
            std::cout
                << exposure.getId()
                << " | "
                << exposure.getTargetId()
                << " | "
                << TimeUtils::toISO8601(
                    exposure.getStartTime()
                )
                << " -> "
                << TimeUtils::toISO8601(
                    exposure.getEndTime()
                )
                << " | "
                << exposure.getDurationSeconds()
                << " s\n";
        }

        std::cout
            << "Total exposure       : "
            << session->getTotalExposureSeconds()
            << " s\n"

            << "Idle duration        : "
            << session->getIdleDurationSeconds()
            << " s\n"

            << "Duty cycle           : "
            << session->getDutyCycle() * 100.0
            << "%\n";
    }

    // 10. 전체 최적화 통계
    void printSummary(const Result& result)
    {
        std::cout
            << "\n====================================\n"
            << "Optimization Summary\n"
            << "====================================\n"

            << "Search positions     : "
            << result.totalSearchPositions << '\n'

            << "Evaluated candidates : "
            << result.getCandidateCount() << '\n'

            << "Eligible candidates  : "
            << result.getEligibleCandidateCount() << '\n'

            << "Rejected candidates  : "
            << result.getRejectedCandidateCount() << '\n'

            << "Eligible ratio       : "
            << result.getEligibleCandidateRatio() * 100.0
            << "%\n"

            << "Search completion    : "
            << result.getSearchCompletionRatio() * 100.0
            << "%\n"

            << "Solution found       : "
            << yesNo(result.hasSolution()) << '\n'

            << "Baseline eligible    : "
            << yesNo(result.hasEligibleBaseline()) << '\n'

            << "Search completed     : "
            << yesNo(result.searchCompleted) << '\n'

            << "Exhaustive completed : "
            << yesNo(result.isExhaustiveSearchCompleted())
            << '\n'

            << "Candidate limit      : "
            << yesNo(result.candidateLimitReached) << '\n'

            << "Stopped early        : "
            << yesNo(result.stoppedEarly) << '\n'

            << "Crossing evaluations : "
            << result.totalCrossingEvaluations << '\n'

            << "Visibility evaluations: "
            << result.totalVisibilityEvaluations << '\n'

            << "Brightness evaluations: "
            << result.totalBrightnessEvaluations << '\n'

            << "Crossing analysis    : "
            << result.crossingAnalysisMilliseconds << " ms\n"

            << "Optimization time    : "
            << result.optimizationMilliseconds << " ms\n"

            << "Total execution time : "
            << result.executionMilliseconds << " ms\n"

            << "Quality warnings     : "
            << yesNo(result.hasQualityWarnings()) << '\n';

        std::cout << "\n[Rejected Candidate Statistics]\n";

        using Status = ObservationCandidateStatus;

        const std::vector<Status> rejectedStatuses{
            Status::TargetBelowMinimumAltitude,
            Status::SkyTooBright,
            Status::IncompleteCoverage,
            Status::ExcessiveGeometricInterference,
            Status::ExcessiveBrightInterference,
            Status::ExcessiveUnknownInterference
        };

        for (const auto status : rejectedStatuses)
        {
            std::cout
                << Scorer::statusToString(status)
                << ": "
                << result.getStatusCount(status)
                << '\n';
        }

        std::cout
            << "\n[NOTE] Visibility and interference "
            << "are sampling-based estimates.\n"

            << "[NOTE] Exhaustive search guarantees the "
            << "best evaluated grid position only when "
            << "the complete grid is evaluated.\n"

            << "[NOTE] Greedy search may miss a better "
            << "later schedule.\n"

            << "[NOTE] Photometric properties are assumed.\n"

            << "[NOTE] Predicted interference is not "
            << "measured image damage.\n";
    }

    // 11. 최적화 실행
    void runOptimization(int argc, char* argv[])
    {
        if (argc < 20)
        {
            throw std::invalid_argument(
                "Insufficient optimization arguments."
            );
        }

        const auto indices = parseIndices(argv[3]);

        const std::string targetId = argv[5];

        const auto earliest =
            TimeUtils::parseISO8601(argv[6]);

        const auto latest =
            TimeUtils::parseISO8601(argv[7]);

        const double exposureSeconds =
            parseDouble(argv[8], "exposureSeconds");

        const double gapSeconds =
            parseDouble(argv[9], "gapSeconds");

        const auto count =
            parseUnsigned(argv[10], "count");

        const Observer observer(
            "CLI Observer",
            GeodeticCoordinate{
                parseDouble(argv[11], "latitude"),
                parseDouble(argv[12], "longitude"),
                parseDouble(argv[13], "altitudeKm")
            }
        );

        const double area =
            parseDouble(argv[14], "areaM2");

        const double reflectance =
            parseDouble(argv[15], "reflectance");

        Config config;

        config.objective =
            parseObjective(argv[16]);

        config.strategy =
            parseStrategy(argv[17]);

        // 11-1. 망원경 시야
        const std::string shape = argv[18];

        int next = 20;

        const FieldOfView fieldOfView = [&]()
        {
            if (shape == "circular")
            {
                return FieldOfView::circular(
                    parseDouble(argv[19], "diameter")
                );
            }

            if (shape == "rectangular")
            {
                if (argc < 21)
                {
                    throw std::invalid_argument(
                        "Rectangular FOV requires width and height."
                    );
                }

                next = 21;

                return FieldOfView::rectangular(
                    parseDouble(argv[19], "width"),
                    parseDouble(argv[20], "height")
                );
            }

            throw std::invalid_argument(
                "Invalid FOV shape."
            );
        }();

        if (argc > next + 8)
        {
            throw std::invalid_argument(
                "Too many optimization arguments."
            );
        }

        double positionAngle = 0.0;

        config.crossingConfig.stepSeconds = 1.0;
        config.crossingConfig.maxSubstepSeconds = 1.0;

        // 11-2. 선택적 최적화 설정
        if (argc > next)
        {
            config.searchStepSeconds =
                parseDouble(argv[next++], "searchStep");
        }

        if (argc > next)
        {
            config.visibilityStepSeconds =
                parseDouble(argv[next++], "visibilityStep");
        }

        if (argc > next)
        {
            const double step =
                parseDouble(argv[next++], "crossingStep");

            config.crossingConfig.stepSeconds = step;
            config.crossingConfig.maxSubstepSeconds = step;
        }

        if (argc > next)
        {
            config.brightnessConfig.samplingStepSeconds =
                parseDouble(argv[next++], "brightnessStep");
        }

        if (argc > next)
        {
            positionAngle =
                parseDouble(argv[next++], "positionAngle");
        }

        if (argc > next)
        {
            config.requireDarkSky =
                parseBool(argv[next++]);
        }

        if (argc > next)
        {
            config.brightnessConfig.brightnessConfig
                .limitingMagnitude =
                    parseDouble(
                        argv[next++],
                        "limitingMagnitude"
                    );
        }

        if (argc > next)
        {
            config.maxCandidates =
                parseUnsigned(
                    argv[next++],
                    "maxCandidates"
                );
        }

        config.validate();

        // 11-3. 천체 카탈로그 로드
        const auto catalog =
            TargetCatalogParser::loadFromFile(argv[4]);

        const auto& target =
            catalog.getById(targetId);

        // 11-4. 관측 최적화 요청 생성
        const ObservationOptimizationRequest request(
            target.getId(),
            earliest,
            latest,
            exposureSeconds,
            gapSeconds,
            count,
            positionAngle
        );

        // 11-5. 위성 데이터 로드
        const auto satellites = loadSatellites(
            argv[1],
            argv[2],
            indices,
            area,
            reflectance
        );

        // 11-6. 최적화 엔진 생성
        const Optimizer optimizer(config);

        printRequest(
            request,
            optimizer.getConfig(),
            satellites.propagators.size()
        );

        std::cout
            << "Projected area       : "
            << area << " m^2 (ASSUMED)\n"

            << "Diffuse reflectance  : "
            << reflectance << '\n';

        // 11-7. 최적화 수행
        const auto result = optimizer.optimize(
            request,
            target,
            observer,
            fieldOfView,
            satellites.propagators,
            satellites.properties
        );

        // 11-8. 결과 출력
        printCandidate(
            "Baseline Observation",
            result.getBaselineCandidate()
        );

        printCandidate(
            "Optimized Observation",
            result.getBestCandidate()
        );

        printRanking(result);
        printComparison(result);
        printSchedule(result, request);
        printSummary(result);
    }
}

// 12. Main
int main(int argc, char* argv[])
{
    std::cout
        << std::fixed
        << std::setprecision(10);

    if (argc < 2)
    {
        printUsage();
        return 1;
    }

    const std::string command = argv[1];

    if (command == "--help" ||
        command == "-h" ||
        command == "help")
    {
        printUsage();
        return 0;
    }

    try
    {
        runOptimization(argc, argv);

        std::cout
            << "\nOptimization completed successfully.\n";

        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr
            << "\n[ERROR] "
            << exception.what() << '\n';

        return 1;
    }
}