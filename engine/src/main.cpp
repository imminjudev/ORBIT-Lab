
#include <iostream>
#include <iomanip>
#include <exception>

#include "satellite/OMM.hpp"
#include "satellite/OMMParser.hpp"
#include "satellite/Satellite.hpp"

using orbit::OMM;
using orbit::OMMParser;
using orbit::Satellite;

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    try
    {
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        std::cout << "[INFO] Loaded satellites: "
                  << records.size() << "\n\n";

        std::cout << std::fixed
                  << std::setprecision(8);

        for (const OMM& omm : records)
        {
            Satellite satellite(
                omm.noradId,
                omm.name.empty()
                    ? "UNKNOWN"
                    : omm.name
            );

            std::cout << "[SATELLITE]\n";

            std::cout << "Name: "
                      << satellite.getName() << "\n";

            std::cout << "NORAD ID: "
                      << satellite.getNoradId() << "\n";

            std::cout << "Object ID: "
                      << omm.objectId << "\n";

            std::cout << "Epoch: "
                      << omm.epoch << "\n";

            std::cout << "\n[ORBITAL ELEMENTS]\n";

            std::cout << "Inclination: "
                      << omm.inclination << " deg\n";

            std::cout << "RAAN: "
                      << omm.raan << " deg\n";

            std::cout << "Eccentricity: "
                      << omm.eccentricity << "\n";

            std::cout << "Argument of Perigee: "
                      << omm.argumentOfPerigee
                      << " deg\n";

            std::cout << "Mean Anomaly: "
                      << omm.meanAnomaly << " deg\n";

            std::cout << "Mean Motion: "
                      << omm.meanMotion
                      << " rev/day\n";

            std::cout << "Mean Orbital Period: "
                      << 1440.0 / omm.meanMotion
                      << " min\n";

            std::cout << "\n[SGP4 PARAMETERS]\n";

            std::cout << std::scientific;

            std::cout << "BSTAR: "
                      << omm.bstar << "\n";

            std::cout << "Mean Motion Dot: "
                      << omm.meanMotionDot << "\n";

            std::cout << "Mean Motion DDot: "
                      << omm.meanMotionDDot << "\n";

            std::cout << std::fixed;

            std::cout << "Revolution Number: "
                      << omm.revolutionNumber << "\n";

            std::cout << "Ephemeris Type: "
                      << omm.ephemerisType << "\n\n";
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
