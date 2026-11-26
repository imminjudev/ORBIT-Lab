
#include <iostream>
#include <iomanip>
#include <exception>
#include <chrono>
#include <string>
#include <cmath>

#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"
#include "observation/OpticalVisibilityAnalyzer.hpp"

#include "astronomy/SolarPositionCalculator.hpp"
#include "astronomy/EclipseCalculator.hpp"

using namespace orbit;

// 특정 시점의 광학 관측 상태 출력
void printState(
    const std::string& label,
    const OpticalVisibilityState& state
)
{
    std::cout << "[" << label << "]\n";

    std::cout << "UTC: "
              << TimeUtils::toISO8601(
                     state.timestamp
                 )
              << "\n";

    std::cout << "Satellite Azimuth: ";

    if (state.satelliteObservation.azimuthDefined)
    {
        std::cout
            << state.satelliteObservation.azimuth
            << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << "Satellite Elevation: "
              << state.satelliteObservation.elevation
              << " deg\n";

    std::cout << "Satellite Range: "
              << state.satelliteObservation.range
              << " km\n";

    std::cout << "Solar Elevation: "
              << state.solarObservation.elevation
              << " deg\n";

    std::cout << "Twilight: "
              << SolarPositionCalculator
                    ::twilightToString(
                        state.solarObservation.twilight
                    )
              << "\n";

    std::cout << "Eclipse Type: "
              << EclipseCalculator::typeToString(
                     state.eclipseState.type
                 )
              << "\n";

    std::cout << "Illumination: "
              << state.eclipseState.illuminationFraction
                 * 100.0
              << " %\n";

    std::cout << std::boolalpha;

    std::cout << "Elevation Satisfied: "
              << state.elevationSatisfied
              << "\n";

    std::cout << "Darkness Satisfied: "
              << state.darknessSatisfied
              << "\n";

    std::cout << "Illumination Satisfied: "
              << state.illuminationSatisfied
              << "\n";

    std::cout << "Optical Candidate: "
              << state.isVisible()
              << "\n\n";
}

// 광학 관측 후보 구간 검증
bool validateWindow(
    const OpticalObservationWindow& window,
    const PassPrediction& pass,
    const OpticalVisibilityConfig& config
)
{
    // 시작 및 종료 시각 검사
    if (window.start.timestamp >=
        window.end.timestamp)
    {
        return false;
    }

    // 위성 통과 구간 내부인지 검사
    if (window.start.timestamp <
            pass.aos.timestamp ||
        window.end.timestamp >
            pass.los.timestamp)
    {
        return false;
    }

    // 최적 관측 시각 검사
    if (window.bestObservation.timestamp <
            window.start.timestamp ||
        window.bestObservation.timestamp >
            window.end.timestamp)
    {
        return false;
    }

    // 위성 식별 정보 검사
    if (window.noradId != pass.noradId ||
        window.observerName != pass.observerName)
    {
        return false;
    }

    // 각 관측 시점의 조건 검사
    const auto satisfies =
        [&](const OpticalVisibilityState& state)
    {
        return
            state.isVisible() &&

            std::isfinite(
                state.satelliteObservation.elevation
            ) &&

            std::isfinite(
                state.solarObservation.elevation
            ) &&

            std::isfinite(
                state.eclipseState.illuminationFraction
            ) &&

            state.satelliteObservation.elevation
                >= config.minElevation &&

            state.solarObservation.elevation
                <= config.maxSolarElevation &&

            state.eclipseState.illuminationFraction
                >= config.minIllumination &&

            state.eclipseState.illuminationFraction
                <= 1.0;
    };

    if (!satisfies(window.start) ||
        !satisfies(window.end) ||
        !satisfies(window.bestObservation))
    {
        return false;
    }

    // 최적 샘플 고도각 검사
    if (window.bestObservation
            .satelliteObservation.elevation <
        window.start.satelliteObservation.elevation ||

        window.bestObservation
            .satelliteObservation.elevation <
        window.end.satelliteObservation.elevation)
    {
        return false;
    }

    return true;
}

// 광학 관측 후보 구간 출력
void printWindow(
    const OpticalObservationWindow& window,
    std::size_t index
)
{
    std::cout
        << "------------------------------------\n";

    std::cout
        << "OPTICAL WINDOW #" << index << "\n";

    std::cout
        << "------------------------------------\n";

    std::cout << "Satellite: "
              << window.satelliteName
              << "\n";

    std::cout << "Observer: "
              << window.observerName
              << "\n\n";

    printState(
        "OPTICAL START",
        window.start
    );

    printState(
        "BEST OBSERVATION SAMPLE",
        window.bestObservation
    );

    printState(
        "OPTICAL END",
        window.end
    );

    std::cout << "Optical Duration: "
              << window.getDurationSeconds()
              << " sec\n";

    std::cout << "Optical Duration: "
              << window.getDurationMinutes()
              << " min\n";

    std::cout << "Clipped At Pass Start: "
              << std::boolalpha
              << window.clippedAtStart
              << "\n";

    std::cout << "Clipped At Pass End: "
              << window.clippedAtEnd
              << "\n";
}

int main()
{
    std::cout
        << "====================================\n";

    std::cout
        << "          ORBIT Lab v0.1.0          \n";

    std::cout
        << "  Satellite Orbit Simulation Engine \n";

    std::cout
        << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(6);

        // --------------------------------
        // 1. ISS 데이터 읽기
        // --------------------------------

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;

        propagator.initialize(iss);

        // --------------------------------
        // 2. 관측자 설정
        // --------------------------------

        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        // --------------------------------
        // 3. 위성 통과 탐색 설정
        // --------------------------------

        PassSearchConfig passConfig;

        passConfig.minElevation = 10.0;
        passConfig.stepSeconds = 30.0;
        passConfig.timeTolerance = 0.1;

        PassPredictor predictor(passConfig);

        // --------------------------------
        // 4. 광학 관측 조건 설정
        // --------------------------------

        OpticalVisibilityConfig opticalConfig;

        opticalConfig.minElevation = 10.0;

        opticalConfig.maxSolarElevation = -6.0;

        opticalConfig.minIllumination = 0.1;

        opticalConfig.stepSeconds = 5.0;

        opticalConfig.timeTolerance = 0.1;

        OpticalVisibilityAnalyzer analyzer(
            opticalConfig
        );

        // --------------------------------
        // 5. 탐색 기간 설정
        // --------------------------------

        const auto start =
            propagator.getEpoch();

        const auto end =
            TimeUtils::addMinutes(
                start,
                1440.0
            );

        std::cout << "[CONFIGURATION]\n";

        std::cout << "Satellite: "
                  << iss.name
                  << "\n";

        std::cout << "NORAD ID: "
                  << iss.noradId
                  << "\n";

        std::cout << "Observer: "
                  << observer.getName()
                  << "\n";

        std::cout << "Start UTC: "
                  << TimeUtils::toISO8601(start)
                  << "\n";

        std::cout << "End UTC: "
                  << TimeUtils::toISO8601(end)
                  << "\n";

        std::cout << "Minimum Satellite Elevation: "
                  << opticalConfig.minElevation
                  << " deg\n";

        std::cout << "Maximum Solar Elevation: "
                  << opticalConfig.maxSolarElevation
                  << " deg\n";

        std::cout << "Minimum Illumination: "
                  << opticalConfig.minIllumination
                     * 100.0
                  << " %\n";

        std::cout << "Optical Search Step: "
                  << opticalConfig.stepSeconds
                  << " sec\n";

        std::cout << "Time Tolerance: "
                  << opticalConfig.timeTolerance
                  << " sec\n\n";

        // --------------------------------
        // 6. 위성 통과 탐색
        // --------------------------------

        const auto passStartTime =
            std::chrono::steady_clock::now();

        const auto passes =
            predictor.predictPasses(
                propagator,
                observer,
                iss.noradId,
                iss.name,
                start,
                end
            );

        const auto passEndTime =
            std::chrono::steady_clock::now();

        const std::chrono::duration<
            double, std::milli
        > passElapsed =
            passEndTime - passStartTime;

        // --------------------------------
        // 7. 광학 관측 분석
        // --------------------------------

        std::size_t opticalPasses = 0;

        std::size_t totalWindows = 0;

        std::size_t validWindows = 0;

        std::size_t failedWindows = 0;

        double totalPassDuration = 0.0;

        double totalOpticalDuration = 0.0;

        double opticalAnalysisMilliseconds = 0.0;

        double highestOpticalElevation = -90.0;

        for (std::size_t i = 0;
             i < passes.size();
             ++i)
        {
            const auto& pass = passes[i];

            totalPassDuration +=
                pass.getDurationSeconds();

            std::cout
                << "====================================\n";

            std::cout
                << "GEOMETRIC PASS #" << i + 1 << "\n";

            std::cout
                << "====================================\n";

            std::cout << "AOS: "
                      << TimeUtils::toISO8601(
                             pass.aos.timestamp
                         )
                      << "\n";

            std::cout << "LOS: "
                      << TimeUtils::toISO8601(
                             pass.los.timestamp
                         )
                      << "\n";

            std::cout << "Maximum Elevation: "
                      << pass.maxElevation
                             .observation.elevation
                      << " deg\n";

            std::cout << "Pass Duration: "
                      << pass.getDurationSeconds()
                      << " sec\n\n";

            // 광학 분석 시간 측정
            const auto opticalStartTime =
                std::chrono::steady_clock::now();

            const auto windows =
                analyzer.analyzePass(
                    propagator,
                    observer,
                    pass
                );

            const auto opticalEndTime =
                std::chrono::steady_clock::now();

            const std::chrono::duration<
                double, std::milli
            > opticalElapsed =
                opticalEndTime - opticalStartTime;

            opticalAnalysisMilliseconds +=
                opticalElapsed.count();

            if (windows.empty())
            {
                std::cout
                    << "No Optical Observation Window\n\n";

                continue;
            }

            ++opticalPasses;

            totalWindows += windows.size();

            // --------------------------------
            // 8. 광학 관측 후보 구간 출력
            // --------------------------------

            double passOpticalDuration = 0.0;

            for (std::size_t j = 0;
                 j < windows.size();
                 ++j)
            {
                const auto& window = windows[j];

                printWindow(
                    window,
                    j + 1
                );

                bool success =
                    validateWindow(
                        window,
                        pass,
                        opticalConfig
                    );

                // 이전 관측 구간과 중복 검사
                if (j > 0 &&
                    windows[j - 1].end.timestamp >
                        window.start.timestamp)
                {
                    success = false;
                }

                if (success)
                {
                    ++validWindows;
                }
                else
                {
                    ++failedWindows;
                }

                std::cout << "Validation: "
                          << (success
                              ? "PASS"
                              : "FAIL")
                          << "\n\n";

                passOpticalDuration +=
                    window.getDurationSeconds();

                const double elevation =
                    window.bestObservation
                          .satelliteObservation
                          .elevation;

                if (elevation >
                    highestOpticalElevation)
                {
                    highestOpticalElevation =
                        elevation;
                }
            }

            totalOpticalDuration +=
                passOpticalDuration;

            std::cout << "[PASS OPTICAL SUMMARY]\n";

            std::cout << "Optical Windows: "
                      << windows.size()
                      << "\n";

            std::cout << "Total Optical Duration: "
                      << passOpticalDuration
                      << " sec\n";

            if (pass.getDurationSeconds() > 0.0)
            {
                const double ratio =
                    passOpticalDuration
                    / pass.getDurationSeconds()
                    * 100.0;

                std::cout << "Optical Coverage: "
                          << ratio
                          << " %\n";
            }

            std::cout << "\n";
        }

        // --------------------------------
        // 9. 최종 통계
        // --------------------------------

        std::cout
            << "====================================\n";

        std::cout
            << "             SUMMARY                \n";

        std::cout
            << "====================================\n";

        std::cout << "Total Geometric Passes: "
                  << passes.size()
                  << "\n";

        std::cout << "Passes With Optical Windows: "
                  << opticalPasses
                  << "\n";

        std::cout << "Total Optical Windows: "
                  << totalWindows
                  << "\n";

        std::cout << "Total Geometric Duration: "
                  << totalPassDuration / 60.0
                  << " min\n";

        std::cout << "Total Optical Duration: "
                  << totalOpticalDuration / 60.0
                  << " min\n";

        if (totalPassDuration > 0.0)
        {
            const double coverage =
                totalOpticalDuration
                / totalPassDuration
                * 100.0;

            std::cout << "Overall Optical Coverage: "
                      << coverage
                      << " %\n";
        }

        if (totalWindows > 0)
        {
            std::cout << "Highest Optical Elevation: "
                      << highestOpticalElevation
                      << " deg\n";
        }

        std::cout << "Pass Prediction Time: "
                  << passElapsed.count()
                  << " ms\n";

        std::cout << "Optical Analysis Time: "
                  << opticalAnalysisMilliseconds
                  << " ms\n";

        std::cout << "Validated Windows: "
                  << validWindows
                  << "\n";

        std::cout << "Failed Validations: "
                  << failedWindows
                  << "\n";

        // 전체 지속 시간 검증
        const bool durationValid =
            totalOpticalDuration <=
                totalPassDuration + 1e-6;

        std::cout << "Duration Validation: "
                  << (durationValid
                      ? "PASS"
                      : "FAIL")
                  << "\n";

        if (totalWindows == 0)
        {
            std::cout
                << "Window Validation: NOT EXERCISED\n";
        }

        return failedWindows == 0 &&
               durationValid
                   ? 0
                   : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
