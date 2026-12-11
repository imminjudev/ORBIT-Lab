#include "LargeScaleSimulation.hpp"

#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

#include "optimization/ThreadPool.hpp"

using namespace orbit;

namespace
{
    std::uint64_t parsePositiveInteger(
        const std::string& text
    )
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Invalid positive integer: " + text
            );
        }

        const auto value = std::stoull(text);

        if (value == 0)
        {
            throw std::invalid_argument(
                "Value must be positive"
            );
        }

        return value;
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 7 && argc != 8)
        {
            throw std::invalid_argument(
                "Usage: large_scale_engine "
                "<omm_csv> "
                "<start_utc> "
                "<new_output_dir> "
                "<duration_seconds> "
                "<step_seconds> "
                "<workers> "
                "[metrics|positions]"
            );
        }

        LargeScaleConfig config;

        config.inputFile = argv[1];

        config.startUtc =
            TimeUtils::parseISO8601(argv[2]);

        config.outputDirectory = argv[3];

        config.durationSeconds =
            parsePositiveInteger(argv[4]);

        config.stepSeconds =
            parsePositiveInteger(argv[5]);

        const auto workers =
            parsePositiveInteger(argv[6]);

        if (workers > ThreadPool::MaxWorkers)
        {
            throw std::invalid_argument(
                "Worker count exceeds supported limit"
            );
        }

        config.workerCount =
            static_cast<std::size_t>(workers);

        if (argc == 8)
        {
            const std::string mode = argv[7];

            if (mode == "positions")
            {
                config.exportPositions = true;
            }
            else if (mode != "metrics")
            {
                throw std::invalid_argument(
                    "Unknown output mode"
                );
            }
        }

        std::cout
            << std::fixed
            << std::setprecision(6);

        std::cout
            << "====================================\n"
            << " ORBIT-Lab Large-Scale Engine\n"
            << "====================================\n";

        const LargeScaleSimulation simulation(config);

        const auto result = simulation.run();

        std::cout
            << "\n====================================\n"
            << " SIMULATION SUMMARY\n"
            << "====================================\n"

            << "Total Objects: "
            << result.totalObjects << '\n'

            << "Initialized Objects: "
            << result.initializedObjects << '\n'

            << "Initialization Failures: "
            << result.initializationFailures << '\n'

            << "Frames: "
            << result.frameCount << '\n'

            << "Propagation Attempts: "
            << result.propagationAttempts << '\n'

            << "Successful Propagations: "
            << result.successfulPropagations << '\n'

            << "Failed Propagations: "
            << result.failedPropagations << '\n'

            << "Initialization: "
            << result.initializationMs
            << " ms\n"

            << "Total Propagation: "
            << result.propagationMs
            << " ms\n"

            << "Total Elapsed: "
            << result.totalElapsedMs
            << " ms\n"

            << "Mean Frame: "
            << result.meanFrameMs
            << " ms\n"

            << "Max Frame: "
            << result.maxFrameMs
            << " ms\n"

            << "Throughput: "
            << result.statesPerSecond
            << " states/sec\n"

            << "Simulation Speed: "
            << result.simulationSpeedRatio
            << " x real time\n"

            << "Working Payload: "
            << static_cast<double>(
                result.workingPayloadBytes
            ) / (1024.0 * 1024.0)
            << " MiB\n"

            << "Output Directory: "
            << config.outputDirectory.string()
            << '\n';

        const bool completeCoverage =
            result.initializationFailures == 0 &&
            result.failedPropagations == 0;

        std::cout
            << "Coverage: "
            << (
                completeCoverage
                    ? "COMPLETE"
                    : "PARTIAL"
            )
            << '\n';

        return completeCoverage ? 0 : 2;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << '\n';

        return 1;
    }
}