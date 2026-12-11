#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>

#include "core/TimeUtils.hpp"

namespace orbit
{
    struct LargeScaleConfig
    {
        std::filesystem::path inputFile;
        std::filesystem::path outputDirectory;

        TimeUtils::TimePoint startUtc;

        std::uint64_t durationSeconds{3600};
        std::uint64_t stepSeconds{60};

        std::size_t workerCount{1};

        bool exportPositions{false};
    };

    struct LargeScaleResult
    {
        std::size_t totalObjects{0};
        std::size_t initializedObjects{0};
        std::size_t initializationFailures{0};

        std::uint64_t frameCount{0};

        std::uint64_t propagationAttempts{0};
        std::uint64_t successfulPropagations{0};
        std::uint64_t failedPropagations{0};

        double initializationMs{0.0};
        double propagationMs{0.0};
        double totalElapsedMs{0.0};

        double meanFrameMs{0.0};
        double maxFrameMs{0.0};

        double statesPerSecond{0.0};
        double simulationSpeedRatio{0.0};

        std::uint64_t workingPayloadBytes{0};
    };

    class LargeScaleSimulation
    {
    public:
        explicit LargeScaleSimulation(
            LargeScaleConfig config
        );

        LargeScaleResult run() const;

    private:
        LargeScaleConfig config_;
    };
}