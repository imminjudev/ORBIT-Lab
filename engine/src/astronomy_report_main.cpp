#include "astronomy/AstronomyReportGenerator.hpp"
#include "astronomy/AstronomyCSVReportExporter.hpp"
#include "astronomy/AstronomyJSONReportExporter.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace orbit;

namespace
{
    using Config = AstronomyReportConfig;
    using Report = AstronomyInterferenceReport;
    using Generator = AstronomyReportGenerator;
    using Objective = ObservationOptimizationObjective;
    using Strategy = ObservationOptimizationStrategy;

    // 1. CLI 사용 방법
    void printUsage()
    {
        std::cout
            << "ORBIT-Lab Astronomy Report Engine\n\n"

            << "Usage:\n\n"

            << "astronomy_report_engine "
            << "<omm|tle> <orbitFile> <indices> "
            << "<targetCatalog> <targetId> "
            << "<earliestUTC> <latestUTC> "
            << "<exposureSeconds> <gapSeconds> <count> "
            << "<latitude> <longitude> <altitudeKm> "
            << "<areaM2> <reflectance> "
            << "<geometric|brightness|balanced> "
            << "<exhaustive|greedy> "
            << "<csv|json|both> <outputDirectory> "
            << "circular <diameter> "
            << "[searchStep] [visibilityStep] "
            << "[crossingStep] [brightnessStep] "
            << "[PA] [requireDarkSky:0|1] "
            << "[limitingMagnitude] [maxCandidates]\n\n"

            << "Rectangular FOV: replace circular <diameter> "
            << "with rectangular <width> <height>.\n\n"

            << "Indices: zero-based, comma-separated.\n"
            << "All angles are in degrees.\n"
            << "All durations are in seconds.\n"
            << "Observer altitude is in kilometers.\n"
            << "Photometric properties are assumed.\n\n"

            << "Default search step: 10 seconds.\n"
            << "Default visibility step: 10 seconds.\n"
            << "Default crossing step: 1 second.\n"
            << "Default brightness step: 1 second.\n"
            << "Default position angle: 0 degrees.\n"
            << "Default dark sky requirement: YES.\n"
            << "Default limiting magnitude: 8.0.\n"
            << "Default maximum candidates: 10000.\n";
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

        if (
            processed != text.size() ||
            !std::isfinite(value)
        )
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
        if (
            text.empty() ||
            text.find_first_not_of("0123456789") !=
                std::string::npos
        )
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
        if (
            text.empty() ||
            text.front() == ',' ||
            text.back() == ','
        )
        {
            throw std::invalid_argument(
                "Invalid satellite index list."
            );
        }

        std::istringstream stream(text);

        std::set<std::size_t> unique;
        std::vector<std::size_t> indices;

        std::string token;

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

    enum class OutputFormat
    {
        CSV,
        JSON,
        Both
    };

    OutputFormat parseFormat(const std::string& text)
    {
        if (text == "csv") return OutputFormat::CSV;
        if (text == "json") return OutputFormat::JSON;
        if (text == "both") return OutputFormat::Both;

        throw std::invalid_argument(
            "Output format must be csv, json or both."
        );
    }

    // 3. 위성 카탈로그 초기화
    struct SelectedSatellites
    {
        Generator::PropagatorCatalog propagators;
        Generator::PhotometricCatalog properties;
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
                noradId,
                std::move(propagator)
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

    // 4. 출력 유틸리티
    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    void printOptional(
        const std::optional<double>& value,
        const std::string& unit = ""
    )
    {
        if (value && std::isfinite(*value))
        {
            std::cout << *value << unit;
        }
        else
        {
            std::cout << "N/A";
        }

        std::cout << '\n';
    }

    // 5. 관측 세션 요약 출력
    void printSession(
        const std::string& title,
        const std::optional<AstronomyReportSession>& session
    )
    {
        std::cout
            << "\n------------------------------------\n"
            << title << '\n'
            << "------------------------------------\n";

        if (!session)
        {
            std::cout << "Unavailable\n";
            return;
        }

        std::cout
            << "Start UTC          : "
            << TimeUtils::toISO8601(
                session->session.getStartTime()
            ) << '\n'

            << "End UTC            : "
            << TimeUtils::toISO8601(
                session->session.getEndTime()
            ) << '\n'

            << "Exposure count     : "
            << session->getExposureCount() << '\n'

            << "Total exposure     : "
            << session->getTotalExposureSeconds()
            << " s\n"

            << "Observation eligible: "
            << yesNo(session->isObservationEligible())
            << '\n'

            << "Complete coverage  : "
            << yesNo(session->hasCompleteCoverage())
            << '\n'

            << "Geometric overlap  : ";

        printOptional(
            session->getGeometricOverlapSeconds(),
            " s"
        );

        std::cout << "Geometric ratio    : ";

        printOptional(
            session->getGeometricInterferencePercentage(),
            "%"
        );

        std::cout << "Bright overlap     : ";

        printOptional(
            session->getBrightOverlapSeconds(),
            " s"
        );

        std::cout << "Unknown overlap    : ";

        printOptional(
            session->getUnknownOverlapSeconds(),
            " s"
        );
    }

    // 6. 통합 보고서 요약
    void printReport(const Report& report)
    {
        std::cout
            << "====================================\n"
            << "ORBIT-Lab Astronomy Interference Report\n"
            << "====================================\n"

            << "Schema version     : "
            << Config::SCHEMA_VERSION << '\n'

            << "Report ID          : "
            << report.getReportId() << '\n'

            << "Target             : "
            << report.target.getId()
            << " - "
            << report.target.getName() << '\n'

            << "Satellite count    : "
            << report.getSatelliteCount() << '\n'

            << "Analyzed satellites: "
            << report.getAnalyzedSatelliteCount() << '\n'

            << "Crossing events    : "
            << report.getTotalCrossingEventCount() << '\n'

            << "Crossing evaluations: "
            << report.getTotalCrossingEvaluations() << '\n'

            << "Solution found     : "
            << yesNo(report.hasSolution()) << '\n';

        printSession(
            "Baseline Observation",
            report.baseline
        );

        printSession(
            "Recommended Observation",
            report.recommended
        );

        std::cout
            << "\n====================================\n"
            << "Optimization Comparison\n"
            << "====================================\n"

            << "Improved           : "
            << yesNo(report.hasImprovement()) << '\n'

            << "Geometric reduction: ";

        printOptional(
            report.getGeometricReductionSeconds(),
            " s"
        );

        std::cout << "Reduction percentage: ";

        printOptional(
            report.getGeometricReductionPercentage(),
            "%"
        );

        std::cout << "Objective improvement: ";

        printOptional(
            report.getObjectiveImprovementPercentage(),
            "%"
        );

        std::cout << "Recommended delay  : ";

        printOptional(
            report.getRecommendedDelaySeconds(),
            " s"
        );

        if (report.optimization)
        {
            const auto& optimization =
                *report.optimization;

            std::cout
                << "\nSearch positions   : "
                << optimization.totalSearchPositions << '\n'

                << "Evaluated candidates: "
                << optimization.getCandidateCount() << '\n'

                << "Eligible candidates: "
                << optimization.getEligibleCandidateCount()
                << '\n'

                << "Search completed   : "
                << yesNo(optimization.searchCompleted)
                << '\n'

                << "Exhaustive completed: "
                << yesNo(
                    optimization.isExhaustiveSearchCompleted()
                ) << '\n'

                << "Candidate limit    : "
                << yesNo(optimization.candidateLimitReached)
                << '\n';
        }

        std::cout
            << "\n====================================\n"
            << "Performance Summary\n"
            << "====================================\n"

            << "Crossing analysis  : "
            << report.crossingAnalysisMilliseconds
            << " ms\n"

            << "Optimization       : "
            << report.optimizationMilliseconds
            << " ms\n"

            << "Report analysis    : "
            << report.reportAnalysisMilliseconds
            << " ms\n"

            << "Total execution    : "
            << report.executionMilliseconds
            << " ms\n";

        std::cout << "\n[Quality Warnings]\n";

        for (const auto& warning : report.qualityWarnings)
        {
            std::cout << "- " << warning << '\n';
        }
    }

    // 7. 보고서 파일 내보내기
    void exportReport(
        const Report& report,
        OutputFormat format,
        const std::filesystem::path& directory
    )
    {
        if (directory.empty())
        {
            throw std::invalid_argument(
                "Output directory must not be empty."
            );
        }

        std::cout
            << "\n====================================\n"
            << "Report Export\n"
            << "====================================\n";

        if (
            format == OutputFormat::CSV ||
            format == OutputFormat::Both
        )
        {
            const auto csvDirectory =
                directory / "csv";

            AstronomyCSVReportExporter::
                exportToDirectory(
                    report,
                    csvDirectory
                );

            std::cout
                << "[CSV] "
                << csvDirectory.string()
                << '\n';
        }

        if (
            format == OutputFormat::JSON ||
            format == OutputFormat::Both
        )
        {
            const auto jsonPath =
                directory / "astronomy_report.json";

            AstronomyJSONReportExporter::
                exportToFile(
                    report,
                    jsonPath
                );

            std::cout
                << "[JSON] "
                << jsonPath.string()
                << '\n';
        }
    }

    // 8. CLI 실행
    void runReport(int argc, char* argv[])
    {
        if (argc < 22)
        {
            throw std::invalid_argument(
                "Insufficient astronomy report arguments."
            );
        }

        const auto indices =
            parseIndices(argv[3]);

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

        auto& optimization =
            config.optimizationConfig;

        optimization.objective =
            parseObjective(argv[16]);

        optimization.strategy =
            parseStrategy(argv[17]);

        const auto format =
            parseFormat(argv[18]);

        const std::filesystem::path directory =
            argv[19];

        if (directory.empty())
        {
            throw std::invalid_argument(
                "Output directory must not be empty."
            );
        }

        // 8-1. FOV 설정
        const std::string shape = argv[20];

        int next = 22;

        const FieldOfView fieldOfView = [&]()
        {
            if (shape == "circular")
            {
                return FieldOfView::circular(
                    parseDouble(argv[21], "diameter")
                );
            }

            if (shape == "rectangular")
            {
                if (argc < 23)
                {
                    throw std::invalid_argument(
                        "Rectangular FOV requires width and height."
                    );
                }

                next = 23;

                return FieldOfView::rectangular(
                    parseDouble(argv[21], "width"),
                    parseDouble(argv[22], "height")
                );
            }

            throw std::invalid_argument(
                "Invalid FOV shape."
            );
        }();

        if (argc > next + 8)
        {
            throw std::invalid_argument(
                "Too many astronomy report arguments."
            );
        }

        // 8-2. 선택적 설정
        double positionAngle = 0.0;

        optimization.crossingConfig.stepSeconds = 1.0;

        optimization.crossingConfig.maxSubstepSeconds =
            1.0;

        if (argc > next)
        {
            optimization.searchStepSeconds =
                parseDouble(argv[next++], "searchStep");
        }

        if (argc > next)
        {
            optimization.visibilityStepSeconds =
                parseDouble(argv[next++], "visibilityStep");
        }

        if (argc > next)
        {
            const double step =
                parseDouble(argv[next++], "crossingStep");

            optimization.crossingConfig.stepSeconds =
                step;

            optimization.crossingConfig.maxSubstepSeconds =
                step;
        }

        if (argc > next)
        {
            optimization.brightnessConfig
                .samplingStepSeconds =
                    parseDouble(
                        argv[next++],
                        "brightnessStep"
                    );
        }

        if (argc > next)
        {
            positionAngle =
                parseDouble(argv[next++], "positionAngle");
        }

        if (argc > next)
        {
            optimization.requireDarkSky =
                parseBool(argv[next++]);
        }

        if (argc > next)
        {
            optimization.brightnessConfig.brightnessConfig
                .limitingMagnitude =
                    parseDouble(
                        argv[next++],
                        "limitingMagnitude"
                    );
        }

        if (argc > next)
        {
            optimization.maxCandidates =
                parseUnsigned(
                    argv[next++],
                    "maxCandidates"
                );
        }

        config.reportName =
            targetId + " Astronomy Interference Analysis";

        config.validate();

        // 8-3. 천체 및 관측 요청
        const auto catalog =
            TargetCatalogParser::loadFromFile(argv[4]);

        const auto& target =
            catalog.getById(targetId);

        const ObservationOptimizationRequest request(
            target.getId(),
            earliest,
            latest,
            exposureSeconds,
            gapSeconds,
            count,
            positionAngle
        );

        // 8-4. 위성 데이터 로드
        const auto satellites = loadSatellites(
            argv[1],
            argv[2],
            indices,
            area,
            reflectance
        );

        std::ostringstream description;

        description
            << std::setprecision(17)
            << "Generated by ORBIT-Lab Astronomy Report Engine."
            << " FOV shape=" << shape
            << "; width or diameter deg=" << argv[21];

        if (shape == "rectangular")
        {
            description
                << "; height deg=" << argv[22];
        }

        description
            << "; assumed projected area m2=" << area
            << "; diffuse reflectance=" << reflectance;

        const AstronomyReportSource source{
            argv[1],
            argv[2],
            argv[4],
            description.str()
        };

        // 8-5. 통합 보고서 생성
        const Generator generator(config);

        const auto report = generator.generate(
            request,
            target,
            observer,
            fieldOfView,
            satellites.propagators,
            satellites.properties,
            source
        );

        // 8-6. 결과 출력 및 저장
        printReport(report);

        exportReport(
            report,
            format,
            directory
        );
    }
}

// 9. Main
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

    if (
        command == "--help" ||
        command == "-h" ||
        command == "help"
    )
    {
        printUsage();
        return 0;
    }

    try
    {
        runReport(argc, argv);

        std::cout
            << "\nAstronomy report generated successfully.\n";

        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr
            << "\n[ERROR] "
            << exception.what()
            << '\n';

        return 1;
    }
}