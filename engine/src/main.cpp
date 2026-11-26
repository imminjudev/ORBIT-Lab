
#include <iostream>
#include <iomanip>
#include <exception>

#include "satellite/TLE.hpp"
#include "satellite/TLEParser.hpp"
#include "satellite/Satellite.hpp"

using orbit::TLE;
using orbit::TLEParser;
using orbit::Satellite;

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    try
    {
        const auto records = TLEParser::loadFromFile(
            "data/samples/noaa14.tle"
        );

        std::cout << "[INFO] Loaded satellites: "
                  << records.size() << "\n\n";

        std::cout << std::fixed
                  << std::setprecision(8);

        for (const TLE& tle : records)
        {
            Satellite satellite(
                tle.noradId,
                tle.name
            );

            std::cout << "[SATELLITE]\n";

            std::cout << "Name: "
                      << satellite.getName() << "\n";

            std::cout << "NORAD ID: "
                      << satellite.getNoradId() << "\n";

            std::cout << "\n[ORBITAL ELEMENTS]\n";

            std::cout << "Epoch Year: "
                      << tle.epochYear << "\n";

            std::cout << "Epoch Day: "
                      << tle.epochDay << "\n";

            std::cout << "Inclination: "
                      << tle.inclination << " deg\n";

            std::cout << "RAAN: "
                      << tle.raan << " deg\n";

            std::cout << "Eccentricity: "
                      << tle.eccentricity << "\n";

            std::cout << "Argument of Perigee: "
                      << tle.argumentOfPerigee
                      << " deg\n";

            std::cout << "Mean Anomaly: "
                      << tle.meanAnomaly << " deg\n";

            std::cout << "Mean Motion: "
                      << tle.meanMotion
                      << " rev/day\n";

            std::cout << "Revolution Number: "
                      << tle.revolutionNumber << "\n";

            if (tle.meanMotion > 0.0)
            {
                std::cout << "Mean Orbital Period: "
                          << 1440.0 / tle.meanMotion
                          << " min\n";
            }

            std::cout << "\n";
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
