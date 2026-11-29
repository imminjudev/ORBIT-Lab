#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/FOVCrossingEvent.hpp"
#include "astronomy/FOVCrossingConfig.hpp"
#include "astronomy/FieldOfView.hpp"
#include "astronomy/TargetCatalog.hpp"
#include "astronomy/TargetCatalogParser.hpp"

#include "observation/Observer.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"
#include "core/TimeUtils.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace orbit;

namespace
{
    // ====================================
    // 1. CLI 사용 방법
    // ====================================

    void printUsage()
    {
        std::cout
            << "ORBIT-Lab Satellite FOV Crossing Engine\n\n"

            << "Usage:\n\n"

            << "  crossing_engine "
            << "<omm|tle> <orbitFile> <index> "
            << "<targetCatalog> <targetId> "
            << "<startUTC> <endUTC> "
            << "<latitude> <longitude> <altitudeKm> "
            << "circular <diameter> "
            << "[stepSeconds] [PA] [timeTolerance]\n\n"

            << "  crossing_engine "
            << "<omm|tle> <orbitFile> <index> "
            << "<targetCatalog> <targetId> "
            << "<startUTC> <endUTC> "
            << "<latitude> <longitude> <altitudeKm> "
            << "rectangular <width> <height> "
            << "[stepSeconds] [PA] [timeTolerance]\n\n"

            << "Index starts at zero.\n"
            << "All angles are in degrees.\n"
            << "FOV dimensions are full angles.\n"
            << "Observer altitude is in kilometers.\n"
            << "Default sampling step: 1 second.\n"
            << "Default position angle: 0 degrees.\n"
            << "Default time tolerance: 0.01 seconds.\n"
            << "Minimum satellite altitude: 0 degrees.\n"
            << "Minimum target altitude: 20 degrees.\n";
    }

    // ====================================
    // 2. 실수 입력 파싱
    // ====================================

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

        if (
            processed != text.size() ||
            !std::isfinite(value)
        )
        {
            throw std::invalid_argument(
                "Invalid numeric argument: " + fieldName
            );
        }

        return value;
    }

    // ====================================
    // 3. 위성 인덱스 파싱
    // ====================================

    std::size_t parseIndex(const std::string& text)
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Satellite index must be a non-negative integer."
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
                "Invalid satellite index."
            );
        }

        if (
            value >
                std::numeric_limits<std::size_t>::max()
        )
        {
            throw std::invalid_argument(
                "Satellite index is too large."
            );
        }

        return static_cast<std::size_t>(value);
    }

    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    // ====================================
    // 4. 위성 데이터 로드
    // ====================================

    SGP4Propagator loadPropagator(
        const std::string& format,
        const std::string& filePath,
        std::size_t index
    )
    {
        SGP4Propagator propagator;

        if (format == "omm")
        {
            const auto records =
                OMMParser::loadFromFile(filePath);

            if (index >= records.size())
            {
                throw std::out_of_range(
                    "OMM satellite index is out of range."
                );
            }

            propagator.initialize(records[index]);
        }
        else if (format == "tle")
        {
            const auto records =
                TLEParser::loadFromFile(filePath);

            if (index >= records.size())
            {
                throw std::out_of_range(
                    "TLE satellite index is out of range."
                );
            }

            propagator.initialize(records[index]);
        }
        else
        {
            throw std::invalid_argument(
                "Orbit format must be omm or tle."
            );
        }

        return propagator;
    }

    // ====================================
    // 5. 분석 설정 출력
    // ====================================

    void printConfiguration(
        const FieldOfView& fieldOfView,
        const Observer& observer,
        const AstronomicalTarget& target,
        const FOVCrossingConfig& config,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        double positionAngleDeg
    )
    {
        const auto& location =
            observer.getLocation();

        std::cout
            << "[Analysis Configuration]\n"

            << "Target ID          : "
            << target.getId() << '\n'

            << "Target name        : "
            << target.getName() << '\n'

            << "Start UTC          : "
            << TimeUtils::toISO8601(start) << '\n'

            << "End UTC            : "
            << TimeUtils::toISO8601(end) << '\n'

            << "Observer latitude  : "
            << location.latitude << " deg\n"

            << "Observer longitude : "
            << location.longitude << " deg\n"

            << "Observer altitude  : "
            << location.altitude << " km\n"

            << "FOV shape          : "
            << (fieldOfView.isCircular()
                ? "CIRCULAR" : "RECTANGULAR")
            << '\n'

            << "Full FOV width     : "
            << fieldOfView.getWidthDeg() << " deg\n"

            << "Full FOV height    : "
            << fieldOfView.getHeightDeg() << " deg\n"

            << "Position angle     : "
            << positionAngleDeg << " deg\n"

            << "Effective step     : "
            << config.getEffectiveStepSeconds() << " s\n"

            << "Time tolerance     : "
            << config.timeToleranceSeconds << " s\n"

            << "Min satellite alt  : "
            << config.minimumSatelliteAltitudeDeg << " deg\n"

            << "Min target alt     : "
            << config.minimumTargetAltitudeDeg << " deg\n"

            << "Evaluation budget  : "
            << config.maxEvaluations << "\n\n";
    }

    // ====================================
    // 6. 단일 시야 통과 이벤트 출력
    // ====================================

    void printEvent(
        const FOVCrossingEvent& event,
        std::size_t index,
        bool suspectedDiscontinuity
    )
    {
        std::cout
            << "------------------------------------\n"

            << "Crossing Event #" << index + 1 << '\n'

            << "------------------------------------\n"

            << "NORAD ID           : "
            << event.noradId << '\n'

            << "Target             : "
            << event.targetName << '\n'

            << "Entry UTC          : "
            << TimeUtils::toISO8601(
                event.getEntryTime()
            ) << '\n'

            << "Closest UTC        : "
            << TimeUtils::toISO8601(
                event.getClosestApproachTime()
            ) << '\n'

            << "Exit UTC           : "
            << TimeUtils::toISO8601(
                event.getExitTime()
            ) << '\n'

            << "Duration           : "
            << event.getDurationSeconds() << " s\n"

            << "Min angular sep    : "
            << event.getMinimumAngularSeparationDeg()
            << " deg\n"

            << "Range at closest   : "
            << event.getClosestApproachRangeKm()
            << " km\n"

            << "Altitude at closest: "
            << event.getClosestApproachAltitudeDeg()
            << " deg\n"

            << "Azimuth at closest : ";

        if (event.isClosestApproachAzimuthDefined())
        {
            std::cout
                << event.getClosestApproachAzimuthDeg()
                << " deg\n";
        }
        else
        {
            std::cout << "UNDEFINED\n";
        }

        std::cout
            << "Entry clipped      : "
            << yesNo(event.entryClipped) << '\n'

            << "Exit clipped       : "
            << yesNo(event.exitClipped) << '\n'

            << "Complete event     : "
            << yesNo(event.isComplete()) << '\n'

            << "Entry converged    : "
            << yesNo(event.entryRefined) << '\n'

            << "Exit converged     : "
            << yesNo(event.exitRefined) << '\n'

            << "Closest refined    : "
            << yesNo(event.closestApproachRefined) << '\n'

            << "Candidate samples  : "
            << event.sampleCount << '\n'

            << "Refinement evals   : "
            << event.refinementEvaluations << '\n';

        std::cout << "Entry bracket width: ";

        if (event.entryBoundaryWidthSeconds.has_value())
        {
            std::cout
                << event.entryBoundaryWidthSeconds.value()
                << " s\n";
        }
        else
        {
            std::cout << "N/A\n";
        }

        std::cout << "Exit bracket width : ";

        if (event.exitBoundaryWidthSeconds.has_value())
        {
            std::cout
                << event.exitBoundaryWidthSeconds.value()
                << " s\n";
        }
        else
        {
            std::cout << "N/A\n";
        }

        // 최근접 시점의 접평면 투영 결과
        const auto& projection =
            event.closestApproach
                .containment.projectedCoordinates;

        if (projection.has_value())
        {
            std::cout
                << "Projected X        : "
                << projection->x << '\n'

                << "Projected Y        : "
                << projection->y << '\n'

                << "Horizontal offset  : "
                << projection->horizontalOffsetDeg
                << " deg\n"

                << "Vertical offset    : "
                << projection->verticalOffsetDeg
                << " deg\n";
        }

        if (event.isClipped())
        {
            std::cout
                << "[WARNING] Event is clipped by "
                << "the search interval.\n";
        }

        if (suspectedDiscontinuity)
        {
            std::cout
                << "[WARNING] An internal non-candidate "
                << "sample was detected.\n"

                << "[WARNING] Event duration may include "
                << "an undetected interruption.\n";
        }

        std::cout << '\n';
    }

    // ====================================
    // 7. 전체 분석 통계 출력
    // ====================================

    void printSummary(
        const FOVCrossingAnalysisResult& result,
        double elapsedMilliseconds
    )
    {
        std::cout
            << "====================================\n"
            << "Analysis Summary\n"
            << "====================================\n"

            << "NORAD ID           : "
            << result.noradId << '\n'

            << "Satellite          : "
            << result.satelliteName << '\n'

            << "Target ID          : "
            << result.targetId << '\n'

            << "Target name        : "
            << result.targetName << '\n'

            << "Crossing events    : "
            << result.getEventCount() << '\n'

            << "Complete events    : "
            << result.getCompleteEventCount() << '\n'

            << "Clipped events     : "
            << result.getClippedEventCount() << '\n'

            << "Total duration     : "
            << result.getTotalDurationSeconds()
            << " s\n"

            << "Sampling evals     : "
            << result.samplingEvaluations << '\n'

            << "Candidate samples  : "
            << result.candidateSamples << '\n'

            << "Refinement evals   : "
            << result.refinementEvaluations << '\n'

            << "Total evaluations  : "
            << result.getTotalEvaluations() << '\n'

            << "Maximum sample gap : "
            << result.maximumSampleGapSeconds
            << " s\n"

            << "Unconverged bounds : "
            << result.unconvergedBoundaries << '\n'

            << "Unconverged minima : "
            << result.unconvergedClosestApproaches
            << '\n'

            << "Discontinuous flags: "
            << result.suspectedDiscontinuousEvents.size()
            << '\n'

            << "Approximate frame  : "
            << yesNo(result.usedApproximateFrameTransform)
            << '\n'

            << "Execution time     : "
            << elapsedMilliseconds << " ms\n"

            << "Refinement warnings: "
            << yesNo(result.hasRefinementWarnings())
            << '\n';

        if (!result.hasEvents())
        {
            std::cout
                << "\nNo crossing was detected "
                << "at the configured sampling resolution.\n";
        }

        if (result.usedApproximateFrameTransform)
        {
            std::cout
                << "\n[WARNING] Approximate TEME-to-MOD "
                << "direction transformation was used.\n";
        }

        if (result.hasDetectedDiscontinuity())
        {
            std::cout
                << "[WARNING] Total duration includes "
                << "suspected discontinuous events.\n";
        }

        std::cout
            << "[NOTE] Short crossings between samples "
            << "may be missed.\n"

            << "[NOTE] Illumination and satellite brightness "
            << "are not evaluated.\n";
    }

    // ====================================
    // 8. 통과 분석 실행
    // ====================================

    void runAnalysis(int argc, char* argv[])
    {
        if (argc < 13)
        {
            throw std::invalid_argument(
                "Insufficient crossing arguments."
            );
        }

        // 위성 데이터 설정
        const std::string format = argv[1];
        const std::string orbitFile = argv[2];

        const std::size_t satelliteIndex =
            parseIndex(argv[3]);

        // 천체 카탈로그 설정
        const std::string targetCatalogFile = argv[4];
        const std::string targetId = argv[5];

        // 분석 시간 설정
        const auto start =
            TimeUtils::parseISO8601(argv[6]);

        const auto end =
            TimeUtils::parseISO8601(argv[7]);

        // 관측자 좌표 설정
        const double latitude =
            parseDouble(argv[8], "latitude");

        const double longitude =
            parseDouble(argv[9], "longitude");

        const double altitudeKm =
            parseDouble(argv[10], "altitudeKm");

        // FOV 형태와 크기 설정
        const std::string shape = argv[11];

        int nextArgument = 13;

        const FieldOfView fieldOfView = [&]()
        {
            if (shape == "circular")
            {
                return FieldOfView::circular(
                    parseDouble(argv[12], "diameter")
                );
            }

            if (shape == "rectangular")
            {
                if (argc < 14)
                {
                    throw std::invalid_argument(
                        "Rectangular FOV requires width and height."
                    );
                }

                nextArgument = 14;

                return FieldOfView::rectangular(
                    parseDouble(argv[12], "width"),
                    parseDouble(argv[13], "height")
                );
            }

            throw std::invalid_argument(
                "FOV shape must be circular or rectangular."
            );
        }();

        if (argc > nextArgument + 3)
        {
            throw std::invalid_argument(
                "Too many crossing arguments."
            );
        }

        // ====================================
        // 8-1. 선택적 탐색 설정
        // ====================================

        FOVCrossingConfig config;

        double positionAngleDeg = 0.0;

        if (argc > nextArgument)
        {
            const double stepSeconds =
                parseDouble(
                    argv[nextArgument],
                    "stepSeconds"
                );

            // CLI 입력값을 실제 샘플링 간격으로 사용
            config.stepSeconds = stepSeconds;
            config.maxSubstepSeconds = stepSeconds;

            ++nextArgument;
        }

        if (argc > nextArgument)
        {
            positionAngleDeg =
                parseDouble(
                    argv[nextArgument],
                    "positionAngle"
                );

            ++nextArgument;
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

        // ====================================
        // 8-2. 위성 및 관측자 초기화
        // ====================================

        const SGP4Propagator propagator =
            loadPropagator(
                format,
                orbitFile,
                satelliteIndex
            );

        const Observer observer(
            "CLI Observer",
            GeodeticCoordinate{
                latitude,
                longitude,
                altitudeKm
            }
        );

        // ====================================
        // 8-3. 천체 카탈로그 로드
        // ====================================

        const auto catalog =
            TargetCatalogParser::loadFromFile(
                targetCatalogFile
            );

        const AstronomicalTarget& target =
            catalog.getById(targetId);

        // 위성 데이터 형식별 이름 필드에
        // 의존하지 않는 공통 표시 이름
        const std::string satelliteName =
            orbitFile +
            "#" +
            std::to_string(satelliteIndex);

        // ====================================
        // 8-4. 분석 설정 출력
        // ====================================

        std::cout
            << "====================================\n"
            << "ORBIT-Lab Satellite FOV Crossing\n"
            << "====================================\n\n"

            << "Orbit format       : "
            << format << '\n'

            << "Orbit file         : "
            << orbitFile << '\n'

            << "Satellite index    : "
            << satelliteIndex << '\n'

            << "Orbit epoch        : "
            << TimeUtils::toISO8601(
                propagator.getEpoch()
            ) << "\n\n";

        printConfiguration(
            fieldOfView,
            observer,
            target,
            config,
            start,
            end,
            positionAngleDeg
        );

        // ====================================
        // 8-5. FOV 통과 분석 및 시간 측정
        // ====================================

        const FOVCrossingAnalyzer analyzer(config);

        const auto beginClock =
            std::chrono::steady_clock::now();

        const FOVCrossingAnalysisResult result =
            analyzer.analyze(
                propagator,
                observer,
                target,
                fieldOfView,
                satelliteName,
                start,
                end,
                positionAngleDeg
            );

        const auto endClock =
            std::chrono::steady_clock::now();

        const double elapsedMilliseconds =
            std::chrono::duration<
                double,
                std::milli
            >(
                endClock - beginClock
            ).count();

        // ====================================
        // 8-6. 개별 이벤트 출력
        // ====================================

        for (
            std::size_t i = 0;
            i < result.events.size();
            ++i
        )
        {
            const auto& flags =
                result.suspectedDiscontinuousEvents;

            const bool suspectedDiscontinuity =
                std::binary_search(
                    flags.begin(),
                    flags.end(),
                    i
                );

            printEvent(
                result.events[i],
                i,
                suspectedDiscontinuity
            );
        }

        printSummary(
            result,
            elapsedMilliseconds
        );
    }
}

// ====================================
// 9. Main
// ====================================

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