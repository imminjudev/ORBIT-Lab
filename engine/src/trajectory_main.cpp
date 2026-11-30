#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <stdexcept>
#include <string>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "satellite/TLEParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "coordinates/CoordinateTransform.hpp"

using namespace orbit;

namespace
{
    constexpr int MAX_DURATION_SECONDS = 86400;
    constexpr int MAX_SAMPLES = 10000;

    int parseInteger(const std::string& value)
    {
        std::size_t parsed = 0;

        const int number = std::stoi(value, &parsed);

        if (parsed != value.size())
        {
            throw std::invalid_argument(
                "Invalid integer argument"
            );
        }

        return number;
    }

    std::string wholeSecondUtc(
        const TimeUtils::TimePoint& time
    )
    {
        return TimeUtils::toISO8601(time)
            .substr(0, 19) + "Z";
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 7)
        {
            throw std::invalid_argument(
                "Usage: trajectory_engine "
                "<omm|tle> <orbit_file> <start_utc> "
                "<duration_seconds> <step_seconds> "
                "<output_json>"
            );
        }

        const std::string format = argv[1];
        const std::string inputPath = argv[2];
        const std::string startText = argv[3];

        const int durationSeconds =
            parseInteger(argv[4]);

        const int stepSeconds =
            parseInteger(argv[5]);

        const std::filesystem::path outputPath =
            argv[6];

        // ====================================
        // Validate Sampling Configuration
        // ====================================

        if (durationSeconds < 1 ||
            durationSeconds > MAX_DURATION_SECONDS ||
            stepSeconds < 1 ||
            stepSeconds > 60 ||
            stepSeconds > durationSeconds)
        {
            throw std::invalid_argument(
                "Invalid sampling configuration"
            );
        }

        const int sampleCount =
            (durationSeconds + stepSeconds - 1)
            / stepSeconds + 1;

        if (sampleCount > MAX_SAMPLES)
        {
            throw std::invalid_argument(
                "Sample limit exceeded"
            );
        }

        const auto start =
            TimeUtils::parseISO8601(startText);

        if (startText != wholeSecondUtc(start))
        {
            throw std::invalid_argument(
                "Start time must use whole-second UTC"
            );
        }

        // ====================================
        // Initialize SGP4
        // ====================================

        SGP4Propagator propagator;

        int noradId = 0;

        if (format == "omm")
        {
            const auto records =
                OMMParser::loadFromFile(inputPath);

            if (records.size() != 1)
            {
                throw std::runtime_error(
                    "Exactly one OMM record is required"
                );
            }

            propagator.initialize(records.front());

            noradId = records.front().noradId;
        }
        else if (format == "tle")
        {
            const auto records =
                TLEParser::loadFromFile(inputPath);

            if (records.size() != 1)
            {
                throw std::runtime_error(
                    "Exactly one TLE record is required"
                );
            }

            propagator.initialize(records.front());

            noradId = records.front().noradId;
        }
        else
        {
            throw std::invalid_argument(
                "Unsupported orbital format"
            );
        }

        const auto epoch = propagator.getEpoch();

        const auto end =
            start + std::chrono::seconds(durationSeconds);

        // Operational limit for this visualization.
        const auto maxEpochDistance =
            std::chrono::hours(24 * 30);

        if (start < epoch - maxEpochDistance ||
            end > epoch + maxEpochDistance)
        {
            throw std::invalid_argument(
                "Requested time is too far from orbital epoch"
            );
        }

        // ====================================
        // Prepare JSON Output
        // ====================================

        std::ofstream output(
            outputPath,
            std::ios::out | std::ios::trunc
        );

        if (!output.is_open())
        {
            throw std::runtime_error(
                "Cannot open trajectory output file"
            );
        }

        output.imbue(std::locale::classic());

        output << std::setprecision(17);

        output << "{\n";
        output << "  \"noradId\": " << noradId << ",\n";

        output << "  \"epochUtc\": \""
               << TimeUtils::toISO8601(epoch)
               << "\",\n";

        output << "  \"samples\": [\n";

        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        // ====================================
        // Propagate and Transform
        // ====================================

        for (int i = 0; i < sampleCount; ++i)
        {
            const int elapsedSeconds =
                std::min(i * stepSeconds, durationSeconds);

            const auto time =
                start + std::chrono::seconds(elapsedSeconds);

            const SatelliteState temeState =
                propagator.propagate(time);

            const EarthFixedState ecefState =
                CoordinateTransform::temeToECEF(
                    temeState
                );

            const double x =
                ecefState.position.getX();

            const double y =
                ecefState.position.getY();

            const double z =
                ecefState.position.getZ();

            if (!std::isfinite(x) ||
                !std::isfinite(y) ||
                !std::isfinite(z))
            {
                throw std::runtime_error(
                    "Non-finite ECEF position"
                );
            }

            output << "    {\n";

            output << "      \"timestampUtc\": \""
                   << wholeSecondUtc(time)
                   << "\",\n";

            output << "      \"xKm\": "
                   << x << ",\n";

            output << "      \"yKm\": "
                   << y << ",\n";

            output << "      \"zKm\": "
                   << z << "\n";

            output << "    }";

            if (i + 1 < sampleCount)
            {
                output << ",";
            }

            output << "\n";
        }

        output << "  ]\n";
        output << "}\n";

        output.close();

        if (!output)
        {
            throw std::runtime_error(
                "Failed to write trajectory JSON"
            );
        }

        const auto benchmarkEnd =
            std::chrono::steady_clock::now();

        const std::chrono::duration<double, std::milli>
            elapsed = benchmarkEnd - benchmarkStart;

        std::cout << "ORBIT-Lab Trajectory Engine\n";
        std::cout << "NORAD ID: " << noradId << "\n";
        std::cout << "Samples: " << sampleCount << "\n";
        std::cout << "Reference frame: ECEF\n";
        std::cout << "Position unit: km\n";
        std::cout << "Elapsed: " << elapsed.count()
                  << " ms\n";
        std::cout << "JSON Export: SUCCESS\n";

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }
}