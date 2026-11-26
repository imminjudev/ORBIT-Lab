
#include <iostream>
#include <iomanip>
#include <exception>

#include "core/TimeUtils.hpp"
#include "core/Constants.hpp"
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

void printGeodetic(
    const GeodeticCoordinate& coordinate
)
{
    std::cout << "Latitude: "
              << coordinate.latitude
              << " deg\n";

    std::cout << "Longitude: "
              << coordinate.longitude
              << " deg\n";

    std::cout << "Altitude: "
              << coordinate.altitude
              << " km\n";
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

        const auto time =
            propagator.getEpoch();

        const auto teme =
            propagator.propagate(time);

        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

        const auto geodetic =
            CoordinateTransform::ecefToGeodetic(
                ecef.position
            );

        std::cout << "[SATELLITE]\n";

        std::cout << "Name: "
                  << iss.name << "\n";

        std::cout << "NORAD ID: "
                  << iss.noradId << "\n";

        std::cout << "UTC: "
                  << TimeUtils::toISO8601(time)
                  << "\n\n";

        std::cout << "[ECEF APPROXIMATION]\n";

        std::cout << "Position: ";
        printVector(ecef.position);
        std::cout << " km\n\n";

        std::cout << "[GEODETIC COORDINATES]\n";

        printGeodetic(geodetic);

        // Round trip validation
        const auto restored =
            CoordinateTransform::geodeticToECEF(
                geodetic
            );

        std::cout << "\n[ROUND TRIP TEST]\n";

        std::cout << "Restored ECEF: ";
        printVector(restored);
        std::cout << " km\n";

        std::cout << "Round Trip Error: "
                  << restored.distanceTo(
                         ecef.position
                     )
                  << " km\n";

        // Equator validation
        std::cout << "\n[EQUATOR TEST]\n";

        const Vector3 equator(
            constants::WGS84_A,
            0.0,
            0.0
        );

        printGeodetic(
            CoordinateTransform::ecefToGeodetic(
                equator
            )
        );

        // North pole validation
        std::cout << "\n[NORTH POLE TEST]\n";

        const Vector3 northPole(
            0.0,
            0.0,
            constants::WGS84_B
        );

        printGeodetic(
            CoordinateTransform::ecefToGeodetic(
                northPole
            )
        );

        // Observer coordinate example
        std::cout << "\n[OBSERVER TEST]\n";

        const GeodeticCoordinate observer{
            36.8151,
            127.1139,
            0.05
        };

        printGeodetic(observer);

        const auto observerECEF =
            CoordinateTransform::geodeticToECEF(
                observer
            );

        std::cout << "Observer ECEF: ";
        printVector(observerECEF);
        std::cout << " km\n";

        const auto restoredObserver =
            CoordinateTransform::ecefToGeodetic(
                observerECEF
            );

        std::cout << "\n[RESTORED OBSERVER]\n";

        printGeodetic(restoredObserver);
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
