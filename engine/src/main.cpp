
#include <iostream>
#include <iomanip>
#include <chrono>

#include "satellite/Satellite.hpp"
#include "satellite/SatelliteState.hpp"

using orbit::Vector3;
using orbit::Satellite;
using orbit::SatelliteState;

void printVector(const Vector3& vector)
{
    std::cout << "("
              << vector.getX() << ", "
              << vector.getY() << ", "
              << vector.getZ() << ")";
}

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    std::cout << std::fixed << std::setprecision(3);

    // 위성 객체 생성
    Satellite satellite(25544, "ISS (ZARYA)");

    // 위성 상태 생성
    SatelliteState state;

    state.noradId = satellite.getNoradId();

    // 임의의 테스트 위치 및 속도
    state.position = Vector3(6800.0, 0.0, 0.0);
    state.velocity = Vector3(0.0, 7.66, 0.0);

    state.timestamp =
        std::chrono::system_clock::now();

    // 위성 정보 출력
    std::cout << "[TEST] Satellite\n\n";

    std::cout << "NORAD ID: "
              << satellite.getNoradId() << "\n";

    std::cout << "Name: "
              << satellite.getName() << "\n";

    std::cout << "\n[STATE]\n";

    std::cout << "Position: ";
    printVector(state.position);
    std::cout << " km\n";

    std::cout << "Velocity: ";
    printVector(state.velocity);
    std::cout << " km/s\n";

    std::cout << "Speed: "
              << state.getSpeed()
              << " km/s\n";

    std::cout << "Geocentric Distance: "
              << state.getGeocentricDistance()
              << " km\n";

    return 0;
}
