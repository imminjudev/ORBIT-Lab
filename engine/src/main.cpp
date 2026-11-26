
#include <iostream>
#include <iomanip>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

using orbit::Vector3;
using orbit::TimeUtils;
using orbit::OMMParser;
using orbit::SatelliteState;
using orbit::SGP4Propagator;

void printVector(const Vector3& vector)
{
    std::cout << "("
              << vector.getX() << ", "
              << vector.getY() << ", "
              << vector.getZ() << ")";
}

void printState(const SatelliteState& state)
{
    std::cout << "UTC: "
              << TimeUtils::toISO8601(
                     state.timestamp
                 )
              << "\n";

    std::cout << "Position (TEME): ";
    printVector(state.position);
    std::cout << " km\n";

    std::cout << "Velocity (TEME): ";
    printVector(state.velocity);
    std::cout << " km/s\n";

    std::cout << "Speed: "
              << state.getSpeed()
              << " km/s\n";

    std::cout << "Geocentric Distance: "
              << state.getGeocentricDistance()
              << " km\n";

    // 평균 지구 반지름을 이용한 근사 고도
    constexpr double EARTH_RADIUS = 6371.0;

    std::cout << "Approximate Altitude: "
              << state.getGeocentricDistance()
                 - EARTH_RADIUS
              << " km\n\n";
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

        // OMM 데이터 읽기
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        // SGP4 초기화
        SGP4Propagator propagator;

        propagator.initialize(iss);

        std::cout << "[SATELLITE]\n";

        std::cout << "Name: "
                  << iss.name << "\n";

        std::cout << "NORAD ID: "
                  << iss.noradId << "\n";

        std::cout << "Epoch: "
                  << TimeUtils::toISO8601(
                         propagator.getEpoch()
                     )
                  << "\n";

        std::cout << "SGP4 Initialized: "
                  << std::boolalpha
                  << propagator.isInitialized()
                  << "\n\n";

        // Epoch부터 90분까지 30분 간격 계산
        for (int minute = 0;
             minute <= 90;
             minute += 30)
        {
            std::cout << "[PROPAGATION +"
                      << minute
                      << " MIN]\n";

            const auto state =
                propagator.propagateMinutes(
                    static_cast<double>(minute)
                );

            printState(state);
        }

        // 현재 시각 기준 궤도 예측
        std::cout << "[CURRENT STATE]\n";

        const auto now = TimeUtils::now();

        const auto currentState =
            propagator.propagate(now);

        printState(currentState);
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
