
#include <iostream>
#include <iomanip>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"

using namespace orbit;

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

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;
        propagator.initialize(iss);

        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        PassSearchConfig config;

        config.minElevation = 10.0;
        config.stepSeconds = 30.0;
        config.timeTolerance = 0.1;

        PassPredictor predictor(config);

        const auto start =
            propagator.getEpoch();

        const auto end =
            TimeUtils::addMinutes(
                start, 1440.0
            );

        std::cout << "[PASS SEARCH TEST]\n";

        std::cout << "Satellite: "
                  << iss.name << "\n";

        std::cout << "Observer: "
                  << observer.getName() << "\n";

        std::cout << "Start UTC: "
                  << TimeUtils::toISO8601(start)
                  << "\n";

        std::cout << "End UTC: "
                  << TimeUtils::toISO8601(end)
                  << "\n";

        std::cout << "Minimum Elevation: "
                  << config.minElevation
                  << " deg\n\n";

        int totalSamples = 0;
        int visibleSamples = 0;

        // 24-hour scan with 10-minute intervals
        for (int minute = 0;
             minute <= 1440;
             minute += 10)
        {
            const auto time =
                TimeUtils::addMinutes(
                    start,
                    static_cast<double>(minute)
                );

            const auto event =
                predictor.evaluate(
                    propagator,
                    observer,
                    time
                );

            ++totalSamples;

            if (predictor.isVisible(event))
            {
                ++visibleSamples;

                std::cout << "[VISIBLE SAMPLE]\n";

                std::cout << "UTC: "
                          << TimeUtils::toISO8601(
                                 event.timestamp
                             )
                          << "\n";

                std::cout << "Azimuth: ";

                if (event.observation.azimuthDefined)
                {
                    std::cout
                        << event.observation.azimuth
                        << " deg\n";
                }
                else
                {
                    std::cout << "Undefined\n";
                }

                std::cout << "Elevation: "
                          << event.observation.elevation
                          << " deg\n";

                std::cout << "Range: "
                          << event.observation.range
                          << " km\n\n";
            }
        }

        std::cout << "====================================\n";
        std::cout << "             SUMMARY                \n";
        std::cout << "====================================\n";

        std::cout << "Total Samples: "
                  << totalSamples << "\n";

        std::cout << "Visible Samples: "
                  << visibleSamples << "\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
