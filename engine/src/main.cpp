
#include <iostream>
#include <iomanip>
#include <exception>
#include <numbers>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "coordinates/CoordinateTransform.hpp"

using namespace orbit;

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

    try
    {
        std::cout << std::fixed
                  << std::setprecision(8);

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;
        propagator.initialize(iss);

        // 재현 가능한 테스트를 위해 Epoch 사용
        const auto time = propagator.getEpoch();

        const auto teme =
            propagator.propagate(time);

        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

        const double gmst =
            CoordinateTransform::calculateGMST(time);

        std::cout << "[SATELLITE]\n";
        std::cout << "Name: " << iss.name << "\n";
        std::cout << "NORAD ID: "
                  << iss.noradId << "\n";

        std::cout << "UTC: "
                  << TimeUtils::toISO8601(time)
                  << "\n";

        std::cout << "GMST: "
                  << gmst
                  << " rad\n";

        std::cout << "GMST: "
                  << gmst * 180.0
                     / std::numbers::pi_v<double>
                  << " deg\n\n";

        std::cout << "[TEME]\n";

        std::cout << "Position: ";
        printVector(teme.position);
        std::cout << " km\n";

        std::cout << "Velocity: ";
        printVector(teme.velocity);
        std::cout << " km/s\n\n";

        std::cout << "[ECEF APPROXIMATION]\n";

        std::cout << "Position: ";
        printVector(ecef.position);
        std::cout << " km\n";

        std::cout << "Velocity: ";
        printVector(ecef.velocity);
        std::cout << " km/s\n\n";

        std::cout << "[VALIDATION]\n";

        const double temeDistance =
            teme.position.magnitude();

        const double ecefDistance =
            ecef.position.magnitude();

        std::cout << "TEME Distance: "
                  << temeDistance << " km\n";

        std::cout << "ECEF Distance: "
                  << ecefDistance << " km\n";

        std::cout << "Distance Difference: "
                  << std::abs(
                         temeDistance - ecefDistance
                     )
                  << " km\n";

        // 회전 행렬 역변환 검증
        const auto restored =
            CoordinateTransform::rotateZ(
                ecef.position,
                -gmst
            );

        std::cout << "Round Trip Error: "
                  << restored.distanceTo(
                         teme.position
                     )
                  << " km\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
