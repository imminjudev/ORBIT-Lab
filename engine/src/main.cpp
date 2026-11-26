
#include <iostream>
#include <iomanip>
#include <exception>
#include <string>
#include <chrono>

#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"

#include "astronomy/SolarPositionCalculator.hpp"
#include "astronomy/EclipseCalculator.hpp"

using namespace orbit;

// 조명 상태 출력
void printEclipse(
    const EclipseState& state
)
{
    std::cout << "Eclipse Type: "
              << EclipseCalculator::typeToString(
                     state.type
                 )
              << "\n";

    std::cout << "Illumination: "
              << state.illuminationFraction
                 * 100.0
              << " %\n";

    std::cout << "Earth Angular Radius: "
              << state.earthAngularRadius
              << " deg\n";

    std::cout << "Sun Angular Radius: "
              << state.sunAngularRadius
              << " deg\n";

    std::cout << "Angular Separation: "
              << state.angularSeparation
              << " deg\n";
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

        // ISS 궤도 데이터 읽기
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;

        propagator.initialize(iss);

        // 지상 관측자 설정
        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        const auto epoch =
            propagator.getEpoch();

        std::cout << "[SATELLITE]\n";

        std::cout << "Name: "
                  << iss.name
                  << "\n";

        std::cout << "NORAD ID: "
                  << iss.noradId
                  << "\n";

        std::cout << "Epoch: "
                  << TimeUtils::toISO8601(epoch)
                  << "\n\n";

        // --------------------------------
        // 1. Epoch 시각 조명 상태
        // --------------------------------

        const auto satellite =
            propagator.propagate(epoch);

        const auto sun =
            SolarPositionCalculator::calculate(
                epoch
            );

        const auto eclipse =
            EclipseCalculator::calculate(
                satellite,
                sun
            );

        std::cout << "[EPOCH ECLIPSE STATE]\n";

        printEclipse(eclipse);

        std::cout << "\n";

        // --------------------------------
        // 2. 100분 조명 상태 탐색
        // --------------------------------

        std::cout
            << "====================================\n";

        std::cout
            << "       ORBIT ILLUMINATION SCAN      \n";

        std::cout
            << "====================================\n\n";

        int sunlitSamples = 0;
        int penumbraSamples = 0;
        int umbraSamples = 0;
        int antumbraSamples = 0;

        bool firstSample = true;

        EclipseType previousType =
            EclipseType::Sunlit;

        // 1초 간격으로 100분 탐색
        for (int second = 0;
             second <= 6000;
             ++second)
        {
            const auto time =
                TimeUtils::addMinutes(
                    epoch,
                    second / 60.0
                );

            const auto satelliteState =
                propagator.propagate(time);

            const auto solarPosition =
                SolarPositionCalculator
                    ::calculate(time);

            const auto state =
                EclipseCalculator::calculate(
                    satelliteState,
                    solarPosition
                );

            switch (state.type)
            {
            case EclipseType::Sunlit:
                ++sunlitSamples;
                break;

            case EclipseType::Penumbra:
                ++penumbraSamples;
                break;

            case EclipseType::Umbra:
                ++umbraSamples;
                break;

            case EclipseType::Antumbra:
                ++antumbraSamples;
                break;
            }

            // 조명 상태가 바뀔 때만 출력
            if (firstSample ||
                state.type != previousType)
            {
                std::cout << "[STATE CHANGE]\n";

                std::cout << "Elapsed: "
                          << second
                          << " sec\n";

                std::cout << "UTC: "
                          << TimeUtils::toISO8601(
                                 time
                             )
                          << "\n";

                printEclipse(state);

                std::cout << "\n";
            }

            firstSample = false;
            previousType = state.type;
        }

        std::cout << "[ILLUMINATION SUMMARY]\n";

        std::cout << "Sunlit Samples: "
                  << sunlitSamples
                  << "\n";

        std::cout << "Penumbra Samples: "
                  << penumbraSamples
                  << "\n";

        std::cout << "Umbra Samples: "
                  << umbraSamples
                  << "\n";

        std::cout << "Antumbra Samples: "
                  << antumbraSamples
                  << "\n\n";

        // --------------------------------
        // 3. 위성 통과 탐색
        // --------------------------------

        PassSearchConfig config;

        config.minElevation = 10.0;
        config.stepSeconds = 30.0;
        config.timeTolerance = 0.1;

        PassPredictor predictor(config);

        const auto end =
            TimeUtils::addMinutes(
                epoch,
                1440.0
            );

        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        const auto passes =
            predictor.predictPasses(
                propagator,
                observer,
                iss.noradId,
                iss.name,
                epoch,
                end
            );

        std::cout
            << "====================================\n";

        std::cout
            << "         ISS OPTICAL ANALYSIS       \n";

        std::cout
            << "====================================\n\n";

        std::size_t darkPeakPasses = 0;
        std::size_t illuminatedPeakPasses = 0;
        std::size_t opticalCandidates = 0;

        // --------------------------------
        // 4. 통과 최대 고도각 시점 분석
        // --------------------------------

        for (std::size_t i = 0;
             i < passes.size();
             ++i)
        {
            const auto& pass = passes[i];

            const auto peakTime =
                pass.maxElevation.timestamp;

            // 위성 위치 계산
            const auto satelliteState =
                propagator.propagate(peakTime);

            // 태양 위치 계산
            const auto solarPosition =
                SolarPositionCalculator
                    ::calculate(peakTime);

            // 관측자 주변 조명 상태
            const auto solarObservation =
                SolarPositionCalculator
                    ::observe(
                        solarPosition,
                        observer.getLocation()
                    );

            // 위성 자체의 조명 상태
            const auto eclipseState =
                EclipseCalculator::calculate(
                    satelliteState,
                    solarPosition
                );

            // 관측 조건 판정
            const bool aboveThreshold =
                pass.maxElevation
                    .observation.elevation
                >= config.minElevation;

            const bool darkEnough =
                solarObservation
                    .isDarkEnough(-6.0);

            const bool illuminated =
                eclipseState.isIlluminated();

            // 기초 광학 관측 후보
            const bool opticalCandidate =
                aboveThreshold &&
                darkEnough &&
                illuminated;

            if (darkEnough)
            {
                ++darkPeakPasses;
            }

            if (illuminated)
            {
                ++illuminatedPeakPasses;
            }

            if (opticalCandidate)
            {
                ++opticalCandidates;
            }

            std::cout << "[PASS #"
                      << i + 1
                      << "]\n";

            std::cout << "Peak UTC: "
                      << TimeUtils::toISO8601(
                             peakTime
                         )
                      << "\n";

            std::cout << "Satellite Elevation: "
                      << pass.maxElevation
                             .observation.elevation
                      << " deg\n";

            std::cout << "Satellite Range: "
                      << pass.maxElevation
                             .observation.range
                      << " km\n";

            std::cout << "Solar Elevation: "
                      << solarObservation.elevation
                      << " deg\n";

            std::cout << "Twilight: "
                      << SolarPositionCalculator
                            ::twilightToString(
                                solarObservation.twilight
                            )
                      << "\n";

            printEclipse(eclipseState);

            std::cout << std::boolalpha;

            std::cout << "Above Threshold: "
                      << aboveThreshold
                      << "\n";

            std::cout << "Dark Enough: "
                      << darkEnough
                      << "\n";

            std::cout << "Satellite Illuminated: "
                      << illuminated
                      << "\n";

            std::cout << "Optical Candidate: "
                      << opticalCandidate
                      << "\n\n";
        }

        const auto benchmarkEnd =
            std::chrono::steady_clock::now();

        const std::chrono::duration<
            double, std::milli
        > elapsed =
            benchmarkEnd - benchmarkStart;

        // --------------------------------
        // 5. 최종 결과
        // --------------------------------

        std::cout
            << "====================================\n";

        std::cout
            << "             SUMMARY                \n";

        std::cout
            << "====================================\n";

        std::cout << "Total Passes: "
                  << passes.size()
                  << "\n";

        std::cout << "Passes With Dark Peak: "
                  << darkPeakPasses
                  << "\n";

        std::cout << "Passes With Illuminated Peak: "
                  << illuminatedPeakPasses
                  << "\n";

        std::cout << "Optical Candidates At Peak: "
                  << opticalCandidates
                  << "\n";

        std::cout << "Pass Analysis Time: "
                  << elapsed.count()
                  << " ms\n";

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
