#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/ObservationSession.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "astronomy/FieldOfView.hpp"

#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"
#include "core/TimeUtils.hpp"

#include <chrono>
#include <cmath>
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
    // 1. CLI 사용 방법
    void printUsage()
    {
        std::cout
            << "ORBIT-Lab Exposure Interference Engine\n\n"
            << "Usage:\n\n"
            << "exposure_engine "
            << "<omm|tle> <orbitFile> <indices> "
            << "<targetCatalog> <targetId> <startUTC> "
            << "<exposureSeconds> <gapSeconds> <count> "
            << "<latitude> <longitude> <altitudeKm> "
            << "circular <diameter> "
            << "[stepSeconds] [PA] [timeTolerance]\n\n"
            << "exposure_engine "
            << "<omm|tle> <orbitFile> <indices> "
            << "<targetCatalog> <targetId> <startUTC> "
            << "<exposureSeconds> <gapSeconds> <count> "
            << "<latitude> <longitude> <altitudeKm> "
            << "rectangular <width> <height> "
            << "[stepSeconds] [PA] [timeTolerance]\n\n"
            << "Indices: zero-based, comma-separated (0,1,2).\n"
            << "All angles are in degrees.\n"
            << "FOV dimensions are full angles.\n"
            << "Default sampling step: 1 second.\n"
            << "Default position angle: 0 degrees.\n"
            << "Default time tolerance: 0.01 seconds.\n";
    }

    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    // 2. 실수 입력 검증
    double parseDouble(
        const std::string& text,
        const std::string& fieldName
    )
    {
        std::size_t processed = 0;
        double value = 0.0;

        try
        {
            value = std::stod(text, &processed);
        }
        catch (const std::exception&)
        {
            throw std::invalid_argument(
                "Invalid numeric argument: " + fieldName
            );
        }

        if (processed != text.size() || !std::isfinite(value))
        {
            throw std::invalid_argument(
                "Invalid numeric argument: " + fieldName
            );
        }

        return value;
    }

    // 3. 정수 입력 검증
    std::size_t parseUnsigned(
        const std::string& text,
        const std::string& fieldName
    )
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Invalid unsigned integer: " + fieldName
            );
        }

        unsigned long long value = 0;

        try
        {
            value = std::stoull(text);
        }
        catch (const std::exception&)
        {
            throw std::invalid_argument(
                "Invalid unsigned integer: " + fieldName
            );
        }

        if (value > std::numeric_limits<std::size_t>::max())
        {
            throw std::out_of_range(
                "Integer exceeds range: " + fieldName
            );
        }

        return static_cast<std::size_t>(value);
    }

    // 4. 다수 위성 인덱스 파싱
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

        std::vector<std::size_t> indices;
        std::set<std::size_t> uniqueIndices;

        std::istringstream stream(text);
        std::string token;

        while (std::getline(stream, token, ','))
        {
            const auto index =
                parseUnsigned(token, "satellite index");

            if (!uniqueIndices.insert(index).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite index."
                );
            }

            indices.push_back(index);
        }

        return indices;
    }

    // 5. 선택된 위성 초기화
    struct SelectedSatellite
    {
        std::string name;
        SGP4Propagator propagator;
        int noradId{0};
    };

    template<typename Record>
    std::vector<SelectedSatellite> initializeSatellites(
        const std::vector<Record>& records,
        const std::vector<std::size_t>& indices,
        const std::string& filePath
    )
    {
        std::vector<SelectedSatellite> satellites;
        std::set<int> uniqueIds;

        satellites.reserve(indices.size());

        for (const auto index : indices)
        {
            if (index >= records.size())
            {
                throw std::out_of_range(
                    "Satellite index is out of range."
                );
            }

            auto& satellite = satellites.emplace_back();

            satellite.name =
                filePath + "#" + std::to_string(index);

            satellite.propagator.initialize(records[index]);

            // Epoch 시점에서 NORAD ID를 확인한다.
            const auto state =
                satellite.propagator.propagate(
                    satellite.propagator.getEpoch()
                );

            satellite.noradId = state.noradId;

            if (satellite.noradId <= 0)
            {
                throw std::runtime_error(
                    "Invalid satellite NORAD ID."
                );
            }

            if (!uniqueIds.insert(satellite.noradId).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite NORAD ID."
                );
            }
        }

        return satellites;
    }

    std::vector<SelectedSatellite> loadSatellites(
        const std::string& format,
        const std::string& filePath,
        const std::vector<std::size_t>& indices
    )
    {
        if (format == "omm")
        {
            return initializeSatellites(
                OMMParser::loadFromFile(filePath),
                indices,
                filePath
            );
        }

        if (format == "tle")
        {
            return initializeSatellites(
                TLEParser::loadFromFile(filePath),
                indices,
                filePath
            );
        }

        throw std::invalid_argument(
            "Orbit format must be omm or tle."
        );
    }

    // 6. 관측 세션 설정 출력
    void printSession(
        const ObservationSession& session,
        const FieldOfView& fieldOfView,
        const FOVCrossingConfig& config,
        double positionAngleDeg,
        std::size_t satelliteCount
    )
    {
        std::cout
            << "====================================\n"
            << "ORBIT-Lab Exposure Interference\n"
            << "====================================\n\n"

            << "[Observation Session]\n"

            << "Session ID          : "
            << session.getId() << '\n'

            << "Start UTC           : "
            << TimeUtils::toISO8601(
                session.getStartTime()
            ) << '\n'

            << "End UTC             : "
            << TimeUtils::toISO8601(
                session.getEndTime()
            ) << '\n'

            << "Exposure count      : "
            << session.size() << '\n'

            << "Session duration    : "
            << session.getDurationSeconds() << " s\n"

            << "Total exposure      : "
            << session.getTotalExposureSeconds() << " s\n"

            << "Idle duration       : "
            << session.getIdleDurationSeconds() << " s\n"

            << "Duty cycle          : "
            << session.getDutyCycle() * 100.0 << "%\n"

            << "Satellite count     : "
            << satelliteCount << '\n'

            << "FOV shape           : "
            << (fieldOfView.isCircular()
                ? "CIRCULAR" : "RECTANGULAR") << '\n'

            << "FOV width           : "
            << fieldOfView.getWidthDeg() << " deg\n"

            << "FOV height          : "
            << fieldOfView.getHeightDeg() << " deg\n"

            << "Position angle      : "
            << positionAngleDeg << " deg\n"

            << "Sampling step       : "
            << config.getEffectiveStepSeconds() << " s\n"

            << "Time tolerance      : "
            << config.timeToleranceSeconds << " s\n\n";
    }

    // 7. 개별 노출 분석 결과 출력
    void printExposureResult(
        const ExposureInterferenceResult& result
    )
    {
        std::cout
            << "------------------------------------\n"
            << "Exposure: " << result.getExposureId() << '\n'
            << "------------------------------------\n"

            << "Target ID           : "
            << result.getTargetId() << '\n'

            << "Start UTC           : "
            << TimeUtils::toISO8601(
                result.exposure.getStartTime()
            ) << '\n'

            << "End UTC             : "
            << TimeUtils::toISO8601(
                result.exposure.getEndTime()
            ) << '\n'

            << "Exposure duration   : "
            << result.getExposureDurationSeconds() << " s\n"

            << "Interference count  : "
            << result.getInterferenceCount() << '\n'

            << "Interfering satellites: "
            << result.getInterferingSatelliteCount() << '\n'

            << "Instantaneous contacts: "
            << result.instantaneousContactCount << '\n'

            << "Raw overlap         : "
            << result.getRawOverlapSeconds() << " s\n"

            << "Merged overlap      : "
            << result.getMergedOverlapSeconds() << " s\n"

            << "Duplicate overlap   : "
            << result.getDuplicateOverlapSeconds() << " s\n"

            << "No detected overlap : "
            << result.getNoDetectedInterferenceSeconds()
            << " s\n"

            << "Interference ratio  : "
            << result.getInterferencePercentage() << "%\n"

            << "Complete coverage   : "
            << yesNo(result.hasCompleteCoverage()) << '\n'

            << "Covered satellites  : "
            << result.getFullyCoveredSatelliteCount()
            << "/" << result.getExpectedSatelliteCount()
            << '\n'

            << "Approximate frame   : "
            << yesNo(result.usesApproximateFrameTransform())
            << '\n'

            << "Refinement warnings : "
            << yesNo(result.hasRefinementWarnings()) << '\n'

            << "Quality warnings    : "
            << yesNo(result.hasQualityWarnings()) << '\n';

        // 위성별 분석 범위
        std::cout << "\n[Satellite Coverage]\n";

        for (const auto& coverage : result.coverage)
        {
            std::cout
                << "NORAD " << coverage.noradId
                << " | Analysis: "
                << yesNo(coverage.hasAnalysis())
                << " | Covered: "
                << coverage.getCoveredDurationSeconds()
                << " s | Complete: "
                << yesNo(
                    coverage.coversEntireExposure(
                        result.exposure
                    )
                )
                << '\n';
        }

        // 개별 위성 중첩 구간
        std::cout << "\n[Satellite Interference Intervals]\n";

        for (const auto& interval :
             result.interferenceIntervals)
        {
            std::cout
                << "NORAD " << interval.noradId << '\n'

                << "  Start    : "
                << TimeUtils::toISO8601(
                    interval.getStartTime()
                ) << '\n'

                << "  End      : "
                << TimeUtils::toISO8601(
                    interval.getEndTime()
                ) << '\n'

                << "  Duration : "
                << interval.getDurationSeconds() << " s\n"

                << "  Source min separation: "
                << interval.sourceMinimumAngularSeparationDeg
                << " deg\n"

                << "  Exposure clipped: "
                << yesNo(interval.isClippedByExposure())
                << '\n'

                << "  Source clipped: "
                << yesNo(interval.isSourceEventClipped())
                << '\n'

                << "  Suspected discontinuity: "
                << yesNo(interval.suspectedDiscontinuity)
                << '\n';
        }

        // 중복 제거된 방해 후보 시간
        std::cout << "\n[Merged Interference Intervals]\n";

        for (const auto& span : result.mergedIntervals)
        {
            std::cout
                << TimeUtils::toISO8601(span.startTime)
                << " -> "
                << TimeUtils::toISO8601(span.endTime)
                << " | "
                << span.getDurationSeconds()
                << " s\n";
        }

        // 방해 후보 미검출 시간
        const ExposureInterferenceAnalyzer analyzer;

        const auto remaining =
            analyzer.findUnobstructedIntervals(result);

        std::cout << "\n[No Detected Interference Intervals]\n";

        for (const auto& span : remaining)
        {
            std::cout
                << TimeUtils::toISO8601(span.startTime)
                << " -> "
                << TimeUtils::toISO8601(span.endTime)
                << " | "
                << span.getDurationSeconds()
                << " s\n";
        }

        if (!result.hasCompleteCoverage())
        {
            std::cout
                << "[WARNING] Incomplete satellite coverage.\n";
        }

        if (result.hasSuspectedDiscontinuity())
        {
            std::cout
                << "[WARNING] Overlap duration may include "
                << "an internal interruption.\n";
        }

        std::cout << '\n';
    }

    // 8. 전체 세션 분석 결과 출력
    void printSummary(
        const SessionInterferenceResult& result,
        double crossingMilliseconds,
        double exposureMilliseconds
    )
    {
        std::cout
            << "====================================\n"
            << "Session Analysis Summary\n"
            << "====================================\n"

            << "Session ID          : "
            << result.sessionId << '\n'

            << "Total exposures     : "
            << result.getExposureCount() << '\n'

            << "Affected exposures  : "
            << result.getAffectedExposureCount() << '\n'

            << "Incomplete exposures: "
            << result.getIncompleteExposureCount() << '\n'

            << "Total exposure      : "
            << result.getTotalExposureSeconds() << " s\n"

            << "Raw overlap         : "
            << result.getTotalRawOverlapSeconds() << " s\n"

            << "Merged overlap      : "
            << result.getTotalInterferenceSeconds() << " s\n"

            << "No detected overlap : "
            << result.getTotalNoDetectedInterferenceSeconds()
            << " s\n"

            << "Time interference   : "
            << result.getInterferencePercentage() << "%\n"

            << "Affected exposure ratio: "
            << result.getAffectedExposureRatio() * 100.0
            << "%\n"

            << "Complete coverage   : "
            << yesNo(result.hasCompleteCoverage()) << '\n'

            << "Quality warnings    : "
            << yesNo(result.hasQualityWarnings()) << '\n'

            << "Crossing analysis   : "
            << crossingMilliseconds << " ms\n"

            << "Exposure analysis   : "
            << exposureMilliseconds << " ms\n"

            << "Total analysis time : "
            << crossingMilliseconds + exposureMilliseconds
            << " ms\n\n"

            << "[NOTE] Geometric overlap only.\n"
            << "[NOTE] Overlap ratio is not image damage ratio.\n"
            << "[NOTE] Short crossings may be missed.\n"
            << "[NOTE] No detected interference does not "
            << "guarantee unobstructed observation.\n"
            << "[NOTE] Brightness and illumination "
            << "are not evaluated.\n";
    }

    // 9. 전체 분석 실행
    void runAnalysis(int argc, char* argv[])
    {
        if (argc < 15)
        {
            throw std::invalid_argument(
                "Insufficient exposure arguments."
            );
        }

        const std::string format = argv[1];
        const std::string orbitFile = argv[2];

        const auto indices = parseIndices(argv[3]);

        const std::string catalogFile = argv[4];
        const std::string targetId = argv[5];

        const auto start =
            TimeUtils::parseISO8601(argv[6]);

        const double exposureSeconds =
            parseDouble(argv[7], "exposureSeconds");

        const double gapSeconds =
            parseDouble(argv[8], "gapSeconds");

        const auto count =
            parseUnsigned(argv[9], "exposure count");

        const double latitude =
            parseDouble(argv[10], "latitude");

        const double longitude =
            parseDouble(argv[11], "longitude");

        const double altitudeKm =
            parseDouble(argv[12], "altitudeKm");

        const std::string shape = argv[13];

        int nextArgument = 15;

        // 9-1. FOV 생성
        const FieldOfView fieldOfView = [&]()
        {
            if (shape == "circular")
            {
                return FieldOfView::circular(
                    parseDouble(argv[14], "diameter")
                );
            }

            if (shape == "rectangular")
            {
                if (argc < 16)
                {
                    throw std::invalid_argument(
                        "Rectangular FOV requires width and height."
                    );
                }

                nextArgument = 16;

                return FieldOfView::rectangular(
                    parseDouble(argv[14], "width"),
                    parseDouble(argv[15], "height")
                );
            }

            throw std::invalid_argument(
                "FOV shape must be circular or rectangular."
            );
        }();

        if (argc > nextArgument + 3)
        {
            throw std::invalid_argument(
                "Too many exposure arguments."
            );
        }

        // 9-2. 선택적 탐색 설정
        FOVCrossingConfig config;
        double positionAngleDeg = 0.0;

        if (argc > nextArgument)
        {
            const double step =
                parseDouble(
                    argv[nextArgument++],
                    "stepSeconds"
                );

            config.stepSeconds = step;
            config.maxSubstepSeconds = step;
        }

        if (argc > nextArgument)
        {
            positionAngleDeg =
                parseDouble(
                    argv[nextArgument++],
                    "positionAngle"
                );
        }

        if (argc > nextArgument)
        {
            config.timeToleranceSeconds =
                parseDouble(
                    argv[nextArgument],
                    "timeTolerance"
                );
        }

        config.validate();

        // 9-3. 관측 일정 생성
        ObservationSession session(
            "SESSION-001",
            targetId + " Observation Session"
        );

        session.addRepeatedExposures(
            "EXP",
            targetId,
            start,
            exposureSeconds,
            gapSeconds,
            count
        );

        // 9-4. 천체 및 위성 데이터 초기화
        const auto catalog =
            TargetCatalogParser::loadFromFile(catalogFile);

        const auto& target = catalog.getById(targetId);

        const auto satellites =
            loadSatellites(format, orbitFile, indices);

        const Observer observer(
            "CLI Observer",
            GeodeticCoordinate{
                latitude,
                longitude,
                altitudeKm
            }
        );

        printSession(
            session,
            fieldOfView,
            config,
            positionAngleDeg,
            satellites.size()
        );

        // 9-5. 전체 세션의 위성 통과 분석
        const FOVCrossingAnalyzer crossingAnalyzer(config);

        std::vector<FOVCrossingAnalysisResult> analyses;
        std::vector<int> expectedSatelliteIds;

        analyses.reserve(satellites.size());
        expectedSatelliteIds.reserve(satellites.size());

        const auto crossingStart =
            std::chrono::steady_clock::now();

        for (const auto& satellite : satellites)
        {
            expectedSatelliteIds.push_back(
                satellite.noradId
            );

            auto result = crossingAnalyzer.analyze(
                satellite.propagator,
                observer,
                target,
                fieldOfView,
                satellite.name,
                session.getStartTime(),
                session.getEndTime(),
                positionAngleDeg
            );

            if (result.noradId != satellite.noradId)
            {
                throw std::runtime_error(
                    "Satellite identity mismatch."
                );
            }

            analyses.push_back(std::move(result));
        }

        const auto crossingEnd =
            std::chrono::steady_clock::now();

        // 9-6. 노출 중첩 분석
        const ExposureInterferenceAnalyzer analyzer;

        const auto exposureStart =
            std::chrono::steady_clock::now();

        const auto result = analyzer.analyze(
            session,
            analyses,
            expectedSatelliteIds
        );

        const auto exposureEnd =
            std::chrono::steady_clock::now();

        const double crossingMilliseconds =
            std::chrono::duration<double, std::milli>(
                crossingEnd - crossingStart
            ).count();

        const double exposureMilliseconds =
            std::chrono::duration<double, std::milli>(
                exposureEnd - exposureStart
            ).count();

        // 9-7. 원본 위성 통과 분석 통계
        std::cout << "[Satellite Crossing Results]\n";

        for (const auto& analysis : analyses)
        {
            std::cout
                << "NORAD " << analysis.noradId
                << " | Events: "
                << analysis.getEventCount()
                << " | Duration: "
                << analysis.getTotalDurationSeconds()
                << " s | Evaluations: "
                << analysis.getTotalEvaluations()
                << " | Refinement warnings: "
                << yesNo(analysis.hasRefinementWarnings())
                << '\n';
        }

        std::cout << '\n';

        // 9-8. 개별 노출 및 전체 결과 출력
        for (const auto& exposureResult :
             result.exposureResults)
        {
            printExposureResult(exposureResult);
        }

        printSummary(
            result,
            crossingMilliseconds,
            exposureMilliseconds
        );
    }
}

// 10. Main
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
        runAnalysis(argc, argv);

        std::cout
            << "\nAnalysis completed successfully.\n";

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