#include "astronomy/SatelliteBrightnessCalculator.hpp"
#include "astronomy/BrightnessInterferenceAnalyzer.hpp"
#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "astronomy/EclipseCalculator.hpp"

#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace orbit;

namespace
{
    using Analyzer = BrightnessInterferenceAnalyzer;
    using Properties = SatellitePhotometricProperties;

    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    // 1. CLI 사용 방법
    void printUsage()
    {
        std::cout
            << "ORBIT-Lab Satellite Brightness Engine\n\n"

            << "Point mode:\n"
            << "brightness_engine point "
            << "<omm|tle> <orbitFile> <index> <timeUTC> "
            << "<latitude> <longitude> <altitudeKm> "
            << "<areaM2> <reflectance> "
            << "[limitingMagnitude] [requireDarkSky:0|1] "
            << "[extinctionCoefficient]\n\n"

            << "Exposure mode:\n"
            << "brightness_engine exposure "
            << "<omm|tle> <orbitFile> <indices> "
            << "<targetCatalog> <targetId> <startUTC> "
            << "<exposureSeconds> <gapSeconds> <count> "
            << "<latitude> <longitude> <altitudeKm> "
            << "<areaM2> <reflectance> circular <diameter> "
            << "[crossingStep] [brightnessStep] [PA] "
            << "[timeTolerance] [limitingMagnitude] "
            << "[requireDarkSky:0|1] [extinctionCoefficient]\n\n"

            << "Rectangular FOV: replace circular <diameter> "
            << "with rectangular <width> <height>.\n\n"

            << "Indices: zero-based, comma-separated.\n"
            << "Default crossing and brightness step: 1 s.\n"
            << "Default PA: 0 degrees.\n"
            << "Default time tolerance: 0.01 s.\n"
            << "Default limiting magnitude: 8.0.\n"
            << "Default dark sky requirement: YES.\n"
            << "Default extinction coefficient: 0.2.\n"
            << "All selected satellites use the supplied "
            << "assumed photometric properties.\n";
    }

    // 2. 입력 검증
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
            text.find_first_not_of("0123456789")
                != std::string::npos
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

    // 3. 선택된 위성 및 광학 특성
    struct SelectedSatellites
    {
        Analyzer::PropagatorCatalog propagators;
        Analyzer::PhotometricCatalog properties;
        std::vector<int> ids;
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
                    "Satellite index is out of range."
                );
            }

            SGP4Propagator propagator;
            propagator.initialize(records[index]);

            const auto state = propagator.propagate(
                propagator.getEpoch()
            );

            const int noradId = state.noradId;

            const Properties property(
                noradId,
                areaM2,
                reflectance,
                PhotometricPropertySource::Assumed
            );

            if (!result.propagators.emplace(
                    noradId, std::move(propagator)
                ).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite NORAD ID."
                );
            }

            result.properties.emplace(noradId, property);
            result.ids.push_back(noradId);
        }

        return result;
    }

    SelectedSatellites loadSatellites(
        const std::string& format,
        const std::string& file,
        const std::vector<std::size_t>& indices,
        double areaM2,
        double reflectance
    )
    {
        if (format == "omm")
        {
            return initializeSatellites(
                OMMParser::loadFromFile(file),
                indices, areaM2, reflectance
            );
        }

        if (format == "tle")
        {
            return initializeSatellites(
                TLEParser::loadFromFile(file),
                indices, areaM2, reflectance
            );
        }

        throw std::invalid_argument(
            "Orbit format must be omm or tle."
        );
    }

    // 4. 밝기 설정 파싱
    void parseBrightnessConfig(
        SatelliteBrightnessConfig& config,
        int argc,
        char* argv[],
        int next
    )
    {
        if (argc > next + 3)
        {
            throw std::invalid_argument(
                "Too many arguments."
            );
        }

        if (argc > next)
        {
            config.limitingMagnitude =
                parseDouble(argv[next++], "limitingMagnitude");
        }

        if (argc > next)
        {
            config.requireDarkSky =
                parseBool(argv[next++]);
        }

        if (argc > next)
        {
            config.extinctionCoefficient =
                parseDouble(
                    argv[next], "extinctionCoefficient"
                );
        }

        config.validate();
    }

    // 5. 밝기 상태 문자열
    const char* statusToString(
        SatelliteBrightnessStatus status
    )
    {
        using Status = SatelliteBrightnessStatus;

        switch (status)
        {
        case Status::BelowHorizon:
            return "Below Horizon";

        case Status::BelowMinimumAltitude:
            return "Below Minimum Altitude";

        case Status::NoReflectedSunlight:
            return "No Reflected Sunlight";

        case Status::SkyTooBright:
            return "Sky Too Bright";

        case Status::FainterThanThreshold:
            return "Fainter Than Threshold";

        case Status::BrightEnough:
            return "Bright Enough";
        }

        return "Unknown";
    }

    void printOptional(
        const std::optional<double>& value
    )
    {
        if (value.has_value())
        {
            std::cout << value.value();
        }
        else
        {
            std::cout << "N/A";
        }
    }

    // 6. 공통 모델 제한사항
    void printNotes()
    {
        std::cout
            << "\n[NOTE] Photometric properties are assumed.\n"
            << "[NOTE] Lambertian sphere approximation.\n"
            << "[NOTE] Approximate coordinate transformation.\n"
            << "[NOTE] No attitude or specular reflection model.\n"
            << "[NOTE] Brightness threshold is not a calibrated "
            << "instrument detection limit.\n"
            << "[NOTE] Predicted overlap is not image damage.\n";
    }

    // 7. 단일 시각 밝기 결과
    void printPoint(
        const SatelliteBrightnessResult& result
    )
    {
        std::cout
            << "====================================\n"
            << "Satellite Brightness Result\n"
            << "====================================\n"

            << "NORAD ID            : "
            << result.noradId << '\n'

            << "Timestamp UTC       : "
            << TimeUtils::toISO8601(result.timestamp) << '\n'

            << "Projected area      : "
            << result.projectedAreaM2 << " m^2\n"

            << "Diffuse reflectance : "
            << result.diffuseReflectance << '\n'

            << "Geometric albedo    : "
            << result.geometricAlbedo << '\n'

            << "Property source     : ASSUMED\n"

            << "Observer distance   : "
            << result.observerDistanceKm << " km\n"

            << "Sun distance        : "
            << result.sunDistanceKm << " km\n"

            << "Sun distance AU     : "
            << result.sunDistanceAU << '\n'

            << "Satellite altitude  : "
            << result.getSatelliteAltitudeDeg() << " deg\n"

            << "Solar altitude      : "
            << result.getSolarAltitudeDeg() << " deg\n"

            << "Phase angle         : "
            << result.phaseAngleDeg << " deg\n"

            << "Phase function      : "
            << result.phaseFunction << '\n'

            << "Phase magnitude loss: "
            << result.phaseMagnitudeLoss << '\n'

            << "Eclipse state       : "
            << EclipseCalculator::typeToString(
                result.eclipse.type
            ) << '\n'

            << "Illumination        : "
            << result.getIlluminationFraction() * 100.0
            << "%\n"

            << "Illumination loss   : "
            << result.illuminationMagnitudeLoss << '\n'

            << "Air mass            : ";

        printOptional(result.airMass);

        std::cout
            << "\nAtmospheric loss    : "
            << result.atmosphericExtinctionMagnitude << '\n'

            << "Extinction applied  : "
            << yesNo(result.atmosphericExtinctionApplied)
            << '\n'

            << "Intrinsic magnitude : "
            << result.intrinsicApparentMagnitude << '\n'

            << "Apparent magnitude  : ";

        printOptional(result.apparentMagnitude);

        // 매우 작은 상대 광속은 과학적 표기법 사용
        std::cout
            << std::scientific
            << "\nIntrinsic flux      : "
            << result.intrinsicRelativeFlux
            << "\nObserved flux       : ";

        printOptional(result.relativeFlux);

        std::cout
            << std::fixed
            << "\nLimiting magnitude  : "
            << result.getLimitingMagnitude() << '\n'

            << "Above horizon       : "
            << yesNo(result.aboveHorizon) << '\n'

            << "Dark enough         : "
            << yesNo(result.darkEnough) << '\n'

            << "Require dark sky    : "
            << yesNo(result.config.requireDarkSky) << '\n'

            << "Brightness candidate: "
            << yesNo(result.isBrightnessCandidate()) << '\n'

            << "Status              : "
            << statusToString(result.status) << '\n'

            << "Quality warnings    : "
            << yesNo(result.hasQualityWarnings()) << '\n';

        printNotes();
    }

    // 8. Point Mode
    void runPoint(int argc, char* argv[])
    {
        if (argc < 11 || argc > 14)
        {
            throw std::invalid_argument(
                "Invalid point mode arguments."
            );
        }

        const auto index =
            parseUnsigned(argv[4], "index");

        const auto time =
            TimeUtils::parseISO8601(argv[5]);

        const Observer observer(
            "CLI Observer",
            GeodeticCoordinate{
                parseDouble(argv[6], "latitude"),
                parseDouble(argv[7], "longitude"),
                parseDouble(argv[8], "altitudeKm")
            }
        );

        const double area =
            parseDouble(argv[9], "areaM2");

        const double reflectance =
            parseDouble(argv[10], "reflectance");

        SatelliteBrightnessConfig config;

        parseBrightnessConfig(config, argc, argv, 11);

        const auto satellites = loadSatellites(
            argv[2],
            argv[3],
            {index},
            area,
            reflectance
        );

        const int id = satellites.ids.front();

        const SatelliteBrightnessCalculator calculator(
            config
        );

        const auto result = calculator.calculate(
            satellites.propagators.at(id),
            observer,
            satellites.properties.at(id),
            time
        );

        printPoint(result);
    }

    // 9. 개별 노출 분석 결과
    void printExposure(
        const BrightnessInterferenceResult& result
    )
    {
        std::cout
            << "\n------------------------------------\n"
            << "Exposure: " << result.getExposureId() << '\n'
            << "------------------------------------\n"

            << "Target ID           : "
            << result.getTargetId() << '\n'

            << "Exposure duration   : "
            << result.getExposureDurationSeconds() << " s\n"

            << "Geometric overlap   : "
            << result.getGeometricOverlapSeconds() << " s\n"

            << "Raw bright overlap  : "
            << result.getRawBrightOverlapSeconds() << " s\n"

            << "Merged bright overlap: "
            << result.getBrightOverlapSeconds() << " s\n"

            << "Duplicate bright overlap: "
            << result.getDuplicateBrightOverlapSeconds()
            << " s\n"

            << "Unknown overlap     : "
            << result.getUnknownOverlapSeconds() << " s\n"

            << "Bright interference : "
            << result.getBrightInterferencePercentage()
            << "%\n"

            << "Bright fraction of geometry: "
            << result.getBrightFractionOfGeometricOverlap()
                * 100.0 << "%\n"

            << "Bright satellites   : "
            << result.getBrightSatelliteCount() << '\n'

            << "Brightness evaluations: "
            << result.totalEvaluations << '\n'

            << "Maximum cell length : "
            << result.maximumSampleGapSeconds << " s\n"

            << "Brightest magnitude : ";

        printOptional(result.getBrightestMagnitude());

        std::cout
            << "\nComplete coverage   : "
            << yesNo(result.hasCompleteCoverage()) << '\n'

            << "Quality warnings    : "
            << yesNo(result.hasQualityWarnings()) << '\n'

            << "\n[Satellite Brightness Intervals]\n";

        for (const auto& interval : result.intervalResults)
        {
            std::cout
                << "NORAD " << interval.getNoradId() << '\n'

                << "  Geometric duration : "
                << interval.getGeometricDurationSeconds()
                << " s\n"

                << "  Bright duration     : "
                << interval.getBrightDurationSeconds()
                << " s\n"

                << "  Unknown duration    : "
                << interval.getUnknownDurationSeconds()
                << " s\n"

                << "  Evaluations         : "
                << interval.evaluations << '\n'

                << "  Bright samples      : "
                << interval.brightSamples << '\n'

                << "  Illuminated samples : "
                << interval.illuminatedSamples << '\n'

                << "  Umbra samples       : "
                << interval.umbraSamples << '\n'

                << "  Faint samples       : "
                << interval.faintSamples << '\n'

                << "  Brightest magnitude : ";

            printOptional(interval.brightestMagnitude);

            std::cout << "\n  Brightest time      : ";

            if (interval.brightestTime.has_value())
            {
                std::cout << TimeUtils::toISO8601(
                    interval.brightestTime.value()
                );
            }
            else
            {
                std::cout << "N/A";
            }

            std::cout << '\n';
        }

        std::cout << "\n[Merged Bright Intervals]\n";

        for (const auto& span : result.mergedBrightIntervals)
        {
            std::cout
                << TimeUtils::toISO8601(span.startTime)
                << " -> "
                << TimeUtils::toISO8601(span.endTime)
                << " | "
                << span.getDurationSeconds() << " s\n";
        }

        std::cout << "\n[Merged Unknown Intervals]\n";

        for (const auto& span : result.mergedUnknownIntervals)
        {
            std::cout
                << TimeUtils::toISO8601(span.startTime)
                << " -> "
                << TimeUtils::toISO8601(span.endTime)
                << " | "
                << span.getDurationSeconds() << " s\n";
        }
    }

    // 10. 전체 세션 분석 결과
    void printSummary(
        const SessionBrightnessInterferenceResult& result
    )
    {
        std::cout
            << "\n====================================\n"
            << "Session Brightness Summary\n"
            << "====================================\n"

            << "Session ID          : "
            << result.sessionId << '\n'

            << "Total exposures     : "
            << result.getExposureCount() << '\n'

            << "Bright affected     : "
            << result.getBrightAffectedExposureCount() << '\n'

            << "Incomplete exposures: "
            << result.getIncompleteExposureCount() << '\n'

            << "Total exposure      : "
            << result.getTotalExposureSeconds() << " s\n"

            << "Geometric overlap   : "
            << result.getTotalGeometricOverlapSeconds()
            << " s\n"

            << "Bright overlap      : "
            << result.getTotalBrightOverlapSeconds()
            << " s\n"

            << "Unknown overlap     : "
            << result.getTotalUnknownOverlapSeconds()
            << " s\n"

            << "Bright interference : "
            << result.getBrightInterferencePercentage()
            << "%\n"

            << "Bright affected ratio: "
            << result.getBrightAffectedExposureRatio()
                * 100.0 << "%\n"

            << "Total evaluations   : "
            << result.totalEvaluations << '\n'

            << "Complete coverage   : "
            << yesNo(result.hasCompleteCoverage()) << '\n'

            << "Quality warnings    : "
            << yesNo(result.hasQualityWarnings()) << '\n'

            << "Brightness analysis : "
            << result.executionMilliseconds << " ms\n";

        printNotes();

        std::cout
            << "[NOTE] Midpoint sampling may miss short "
            << "brightness transitions.\n"
            << "[NOTE] Complete coverage does not guarantee "
            << "continuous detection.\n"
            << "[NOTE] Bright and unknown intervals may overlap.\n";
    }

    // 11. Exposure Mode
    void runExposure(int argc, char* argv[])
    {
        if (argc < 18)
        {
            throw std::invalid_argument(
                "Insufficient exposure mode arguments."
            );
        }

        const auto indices = parseIndices(argv[4]);

        const std::string targetId = argv[6];

        const auto start =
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

        const std::string shape = argv[16];

        int next = 18;

        // 11-1. 시야 설정
        const FieldOfView fieldOfView = [&]()
        {
            if (shape == "circular")
            {
                return FieldOfView::circular(
                    parseDouble(argv[17], "diameter")
                );
            }

            if (shape == "rectangular")
            {
                if (argc < 19)
                {
                    throw std::invalid_argument(
                        "Rectangular FOV requires width and height."
                    );
                }

                next = 19;

                return FieldOfView::rectangular(
                    parseDouble(argv[17], "width"),
                    parseDouble(argv[18], "height")
                );
            }

            throw std::invalid_argument(
                "Invalid FOV shape."
            );
        }();

        // 11-2. 탐색 및 밝기 설정
        FOVCrossingConfig crossingConfig;
        BrightnessInterferenceConfig brightnessConfig;

        crossingConfig.stepSeconds = 1.0;
        crossingConfig.maxSubstepSeconds = 1.0;

        double positionAngle = 0.0;

        if (argc > next)
        {
            const double step =
                parseDouble(argv[next++], "crossingStep");

            crossingConfig.stepSeconds = step;
            crossingConfig.maxSubstepSeconds = step;
        }

        if (argc > next)
        {
            brightnessConfig.samplingStepSeconds =
                parseDouble(argv[next++], "brightnessStep");
        }

        if (argc > next)
        {
            positionAngle =
                parseDouble(argv[next++], "positionAngle");
        }

        if (argc > next)
        {
            crossingConfig.timeToleranceSeconds =
                parseDouble(argv[next++], "timeTolerance");
        }

        parseBrightnessConfig(
            brightnessConfig.brightnessConfig,
            argc, argv, next
        );

        crossingConfig.validate();
        brightnessConfig.validate();

        // 11-3. 관측 세션 생성
        ObservationSession session(
            "BRIGHTNESS-SESSION-001",
            targetId + " Brightness Analysis"
        );

        session.addRepeatedExposures(
            "EXP",
            targetId,
            start,
            exposureSeconds,
            gapSeconds,
            count
        );

        const auto catalog =
            TargetCatalogParser::loadFromFile(argv[5]);

        const auto& target = catalog.getById(targetId);

        const auto satellites = loadSatellites(
            argv[2],
            argv[3],
            indices,
            area,
            reflectance
        );

        const FOVCrossingAnalyzer crossingAnalyzer(
            crossingConfig
        );

        const Analyzer brightnessAnalyzer(
            brightnessConfig
        );

        std::cout
            << "====================================\n"
            << "ORBIT-Lab Brightness Interference\n"
            << "====================================\n"

            << "Satellite count     : "
            << satellites.ids.size() << '\n'

            << "Exposure count      : "
            << session.size() << '\n'

            << "Session duration    : "
            << session.getDurationSeconds() << " s\n"

            << "Projected area      : "
            << area << " m^2 (ASSUMED)\n"

            << "Diffuse reflectance : "
            << reflectance << '\n'

            << "Crossing step       : "
            << crossingConfig.getEffectiveStepSeconds()
            << " s\n"

            << "Brightness step     : "
            << brightnessConfig.samplingStepSeconds
            << " s\n"

            << "Limiting magnitude  : "
            << brightnessConfig.brightnessConfig
                .limitingMagnitude << '\n'

            << "Require dark sky    : "
            << yesNo(
                brightnessConfig.brightnessConfig
                    .requireDarkSky
            ) << '\n';

        // 11-4. 기하학적 FOV 통과 분석
        std::vector<FOVCrossingAnalysisResult> analyses;

        analyses.reserve(satellites.ids.size());

        for (const int id : satellites.ids)
        {
            auto crossing = crossingAnalyzer.analyze(
                satellites.propagators.at(id),
                observer,
                target,
                fieldOfView,
                "NORAD-" + std::to_string(id),
                session.getStartTime(),
                session.getEndTime(),
                positionAngle
            );

            std::cout
                << "NORAD " << id
                << " | Crossing events: "
                << crossing.getEventCount()
                << " | Duration: "
                << crossing.getTotalDurationSeconds()
                << " s\n";

            analyses.push_back(std::move(crossing));
        }

        // 11-5. 노출 구간 중첩 분석
        const ExposureInterferenceAnalyzer exposureAnalyzer;

        const auto geometric = exposureAnalyzer.analyze(
            session,
            analyses,
            satellites.ids
        );

        // 11-6. 밝기 기반 중첩 분석
        const auto result = brightnessAnalyzer.analyze(
            geometric,
            satellites.properties,
            satellites.propagators,
            observer
        );

        for (const auto& exposure : result.exposureResults)
        {
            printExposure(exposure);
        }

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

    const std::string mode = argv[1];

    if (mode == "--help" || mode == "-h" || mode == "help")
    {
        printUsage();
        return 0;
    }

    try
    {
        if (mode == "point")
        {
            runPoint(argc, argv);
        }
        else if (mode == "exposure")
        {
            runExposure(argc, argv);
        }
        else
        {
            throw std::invalid_argument(
                "Mode must be point or exposure."
            );
        }

        std::cout
            << "\nAnalysis completed successfully.\n";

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