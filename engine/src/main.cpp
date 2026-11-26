
#include <iostream>
#include <iomanip>
#include <exception>
#include <string>
#include <cmath>

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"

#include "astronomy/SolarPositionCalculator.hpp"

using namespace orbit;

// 벡터 출력
void printVector(
    const Vector3& vector
)
{
    std::cout << "("
              << vector.getX() << ", "
              << vector.getY() << ", "
              << vector.getZ() << ")";
}

// 태양 위치 출력
void printSolarPosition(
    const SolarPosition& sun
)
{
    std::cout << "UTC: "
              << TimeUtils::toISO8601(
                     sun.timestamp
                 )
              << "\n";

    std::cout << "Sun Position: ";

    printVector(sun.equatorialPosition);

    std::cout << " km\n";

    std::cout << "Distance: "
              << sun.distanceAU
              << " AU\n";

    std::cout << "Distance: "
              << sun.distanceKm
              << " km\n";

    std::cout << "Right Ascension: "
              << sun.rightAscension
              << " deg\n";

    std::cout << "Declination: "
              << sun.declination
              << " deg\n\n";
}

// 관측자 기준 태양 정보 출력
void printSolarObservation(
    const SolarObservation& observation
)
{
    std::cout << "Solar Azimuth: ";

    if (observation.azimuthDefined)
    {
        std::cout << observation.azimuth
                  << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << "Solar Elevation: "
              << observation.elevation
              << " deg\n";

    std::cout << "Twilight: "
              << SolarPositionCalculator
                    ::twilightToString(
                        observation.twilight
                    )
              << "\n";

    std::cout << "Dark Enough (-6 deg): "
              << std::boolalpha
              << observation.isDarkEnough()
              << "\n\n";
}

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(6);

        // --------------------------------
        // 1. J2000 태양 위치 테스트
        // --------------------------------

        const auto j2000 =
            TimeUtils::parseISO8601(
                "2000-01-01T12:00:00Z"
            );

        const auto j2000Sun =
            SolarPositionCalculator::calculate(
                j2000
            );

        std::cout << "[J2000 SOLAR TEST]\n";

        printSolarPosition(j2000Sun);

        // 태양 위치 벡터 길이 검증
        const double vectorError =
            std::abs(
                j2000Sun.equatorialPosition
                    .magnitude()
                - j2000Sun.distanceKm
            );

        const bool solarTestPassed =
            std::isfinite(vectorError) &&
            vectorError < 0.001 &&
            j2000Sun.distanceAU > 0.98 &&
            j2000Sun.distanceAU < 0.99 &&
            j2000Sun.declination > -24.0 &&
            j2000Sun.declination < -22.0;

        std::cout << "Vector Length Error: "
                  << vectorError
                  << " km\n";

        std::cout << "Validation: "
                  << (solarTestPassed
                      ? "PASS"
                      : "FAIL")
                  << "\n\n";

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

        std::cout << "[OBSERVER]\n";

        std::cout << "Name: "
                  << observer.getName()
                  << "\n";

        std::cout << "Latitude: "
                  << observer.getLocation()
                         .latitude
                  << " deg\n";

        std::cout << "Longitude: "
                  << observer.getLocation()
                         .longitude
                  << " deg\n\n";

        // --------------------------------
        // 3. 박명 상태 테스트
        // --------------------------------

        std::cout << "[TWILIGHT TEST]\n";

        const double testAngles[] = {
            20.0,
            -3.0,
            -9.0,
            -15.0,
            -25.0
        };

        const TwilightType expected[] = {
            TwilightType::Daylight,
            TwilightType::Civil,
            TwilightType::Nautical,
            TwilightType::Astronomical,
            TwilightType::Night
        };

        int twilightPassed = 0;

        for (int i = 0; i < 5; ++i)
        {
            const auto type =
                SolarPositionCalculator
                    ::classifyTwilight(
                        testAngles[i]
                    );

            const bool success =
                type == expected[i];

            if (success)
            {
                ++twilightPassed;
            }

            std::cout
                << testAngles[i]
                << " deg -> "
                << SolarPositionCalculator
                      ::twilightToString(type)
                << " ["
                << (success ? "PASS" : "FAIL")
                << "]\n";
        }

        std::cout << "\n";

        // --------------------------------
        // 4. 24시간 태양 고도각 변화
        // --------------------------------

        // 2026-11-26 00:00 KST
        const auto dayStart =
            TimeUtils::parseISO8601(
                "2026-11-25T15:00:00Z"
            );

        std::cout << "[24-HOUR SOLAR SCAN]\n\n";

        // 3시간 간격으로 태양 위치 계산
        for (int hour = 0;
             hour <= 24;
             hour += 3)
        {
            const auto time =
                TimeUtils::addMinutes(
                    dayStart,
                    hour * 60.0
                );

            const auto sun =
                SolarPositionCalculator
                    ::calculate(time);

            const auto observation =
                SolarPositionCalculator
                    ::observe(
                        sun,
                        observer.getLocation()
                    );

            std::cout << "[KST +"
                      << hour
                      << " HOURS FROM MIDNIGHT]\n";

            std::cout << "UTC: "
                      << TimeUtils::toISO8601(time)
                      << "\n";

            printSolarObservation(
                observation
            );
        }

        // --------------------------------
        // 5. ISS 통과 예측
        // --------------------------------

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;

        propagator.initialize(iss);

        PassSearchConfig config;

        config.minElevation = 10.0;
        config.stepSeconds = 30.0;
        config.timeTolerance = 0.1;

        PassPredictor predictor(config);

        const auto start =
            propagator.getEpoch();

        const auto end =
            TimeUtils::addMinutes(
                start,
                1440.0
            );

        const auto passes =
            predictor.predictPasses(
                propagator,
                observer,
                iss.noradId,
                iss.name,
                start,
                end
            );

        std::cout
            << "====================================\n";

        std::cout
            << "      ISS SOLAR PASS ANALYSIS       \n";

        std::cout
            << "====================================\n\n";

        std::size_t darkPeakPasses = 0;

        // --------------------------------
        // 6. 통과 시점의 태양 위치 계산
        // --------------------------------

        for (std::size_t i = 0;
             i < passes.size();
             ++i)
        {
            const auto& pass = passes[i];

            // 최대 고도각 시점
            const auto peakTime =
                pass.maxElevation.timestamp;

            // 해당 시점의 태양 위치
            const auto sun =
                SolarPositionCalculator
                    ::calculate(peakTime);

            // 관측자 기준 태양 고도각
            const auto solarObservation =
                SolarPositionCalculator
                    ::observe(
                        sun,
                        observer.getLocation()
                    );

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

            printSolarObservation(
                solarObservation
            );

            if (solarObservation.isDarkEnough())
            {
                ++darkPeakPasses;
            }
        }

        // --------------------------------
        // 7. 최종 요약
        // --------------------------------

        std::cout
            << "====================================\n";

        std::cout
            << "             SUMMARY                \n";

        std::cout
            << "====================================\n";

        std::cout << "Solar Position Test: "
                  << (solarTestPassed
                      ? "PASS"
                      : "FAIL")
                  << "\n";

        std::cout << "Twilight Tests: "
                  << twilightPassed
                  << " / 5\n";

        std::cout << "Total Satellite Passes: "
                  << passes.size()
                  << "\n";

        std::cout << "Passes With Dark Peak: "
                  << darkPeakPasses
                  << "\n";

        std::cout << "Satellite Illumination: "
                  << "NOT IMPLEMENTED\n";

        return solarTestPassed &&
               twilightPassed == 5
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
