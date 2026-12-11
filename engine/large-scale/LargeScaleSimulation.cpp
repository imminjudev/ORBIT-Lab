#include "LargeScaleSimulation.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "optimization/ThreadPool.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <new>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        using Position = std::array<double, 3>;

        constexpr std::size_t MaxObjects = 100000;

        constexpr std::uint64_t MaxDurationSeconds =
            72 * 3600;

        struct ObjectSlot
        {
            int noradId{0};

            SGP4Propagator propagator;

            bool initialized{false};

            std::uint64_t failures{0};
        };

        Position invalidPosition()
        {
            const double nan =
                std::numeric_limits<double>::quiet_NaN();

            return { nan, nan, nan };
        }

        double elapsedMs(Clock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();
        }

        std::ofstream openOutput(
            const std::filesystem::path& path,
            std::ios::openmode mode = std::ios::out
        )
        {
            std::ofstream output(path, mode);

            output.exceptions(
                std::ios::failbit | std::ios::badbit
            );

            output.imbue(std::locale::classic());

            output << std::fixed << std::setprecision(8);

            return output;
        }

        void validateConfig(const LargeScaleConfig& config)
        {
            if (
                config.durationSeconds == 0 ||
                config.durationSeconds > MaxDurationSeconds
            )
            {
                throw std::invalid_argument(
                    "Duration must be between 1 and 259200 seconds"
                );
            }

            if (
                config.stepSeconds == 0 ||
                config.stepSeconds > config.durationSeconds
            )
            {
                throw std::invalid_argument(
                    "Invalid simulation step"
                );
            }

            if (
                config.workerCount == 0 ||
                config.workerCount > ThreadPool::MaxWorkers
            )
            {
                throw std::invalid_argument(
                    "Invalid worker count"
                );
            }

            if (!std::filesystem::is_regular_file(
                config.inputFile
            ))
            {
                throw std::invalid_argument(
                    "Input CSV not found"
                );
            }

            if (std::filesystem::exists(
                config.outputDirectory
            ))
            {
                throw std::runtime_error(
                    "Output directory already exists"
                );
            }
        }

        void writeSummary(
            const LargeScaleConfig& config,
            const LargeScaleResult& result
        )
        {
            auto output = openOutput(
                config.outputDirectory / "summary.json"
            );

            const bool completeCoverage =
                result.initializationFailures == 0 &&
                result.failedPropagations == 0;

            output
                << "{\n"
                << "  \"schemaVersion\": \"1.0.0\",\n"
                << "  \"engine\": \"large_scale_engine\",\n"
                << "  \"referenceFrame\": \"TEME\",\n"
                << "  \"positionUnit\": \"km\",\n"
                << "  \"startUtc\": \""
                << TimeUtils::toISO8601(config.startUtc)
                << "\",\n"
                << "  \"durationSeconds\": "
                << config.durationSeconds << ",\n"
                << "  \"stepSeconds\": "
                << config.stepSeconds << ",\n"
                << "  \"workers\": "
                << config.workerCount << ",\n"
                << "  \"totalObjects\": "
                << result.totalObjects << ",\n"
                << "  \"initializedObjects\": "
                << result.initializedObjects << ",\n"
                << "  \"initializationFailures\": "
                << result.initializationFailures << ",\n"
                << "  \"frameCount\": "
                << result.frameCount << ",\n"
                << "  \"propagationAttempts\": "
                << result.propagationAttempts << ",\n"
                << "  \"successfulPropagations\": "
                << result.successfulPropagations << ",\n"
                << "  \"failedPropagations\": "
                << result.failedPropagations << ",\n"
                << "  \"initializationMs\": "
                << result.initializationMs << ",\n"
                << "  \"propagationMs\": "
                << result.propagationMs << ",\n"
                << "  \"totalElapsedMs\": "
                << result.totalElapsedMs << ",\n"
                << "  \"meanFrameMs\": "
                << result.meanFrameMs << ",\n"
                << "  \"maxFrameMs\": "
                << result.maxFrameMs << ",\n"
                << "  \"statesPerSecond\": "
                << result.statesPerSecond << ",\n"
                << "  \"simulationSpeedRatio\": "
                << result.simulationSpeedRatio << ",\n"
                << "  \"workingPayloadBytes\": "
                << result.workingPayloadBytes << ",\n"
                << "  \"positionsExported\": "
                << (config.exportPositions ? "true" : "false")
                << ",\n"
                << "  \"completeCoverage\": "
                << (completeCoverage ? "true" : "false")
                << "\n}\n";

            output.close();
        }
    }

    LargeScaleSimulation::LargeScaleSimulation(
        LargeScaleConfig config
    )
        : config_(std::move(config))
    {
        validateConfig(config_);
    }

    LargeScaleResult LargeScaleSimulation::run() const
    {
        const auto totalStart = Clock::now();

        LargeScaleResult result;

        std::vector<ObjectSlot> objects;

        // ========================================
        // 1. Load and initialize orbital elements
        // ========================================

        const auto initializationStart = Clock::now();

        {
            const auto records =
                OMMParser::loadFromFile(
                    config_.inputFile.string()
                );

            if (
                records.empty() ||
                records.size() > MaxObjects
            )
            {
                throw std::runtime_error(
                    "Unsupported object count"
                );
            }

            result.totalObjects = records.size();

            objects.resize(records.size());

            std::unordered_set<int> identifiers;

            identifiers.reserve(records.size());

            for (
                std::size_t i = 0;
                i < records.size();
                ++i
            )
            {
                const auto& record = records[i];

                auto& object = objects[i];

                object.noradId = record.noradId;

                if (!identifiers.insert(
                    object.noradId
                ).second)
                {
                    throw std::runtime_error(
                        "Duplicate NORAD ID"
                    );
                }

                try
                {
                    object.propagator.initialize(record);

                    object.initialized = true;

                    ++result.initializedObjects;
                }
                catch (const std::bad_alloc&)
                {
                    throw;
                }
                catch (const std::exception& error)
                {
                    ++result.initializationFailures;

                    if (result.initializationFailures <= 10)
                    {
                        std::cerr
                            << "[INIT ERROR] "
                            << object.noradId
                            << ": "
                            << error.what()
                            << '\n';
                    }
                }
            }
        }

        if (result.initializedObjects == 0)
        {
            throw std::runtime_error(
                "No initialized SGP4 objects"
            );
        }

        result.initializationMs =
            elapsedMs(initializationStart);

        // ========================================
        // 2. Allocate reusable frame buffer
        // ========================================

        const std::size_t objectCount =
            objects.size();

        std::vector<Position> positions(
            objectCount,
            invalidPosition()
        );

        std::vector<unsigned char> valid(
            objectCount,
            0
        );

        result.workingPayloadBytes =
            objects.capacity() * sizeof(ObjectSlot) +
            positions.capacity() * sizeof(Position) +
            valid.capacity() * sizeof(unsigned char);

        const std::uint64_t expectedFrames =
            (config_.durationSeconds +
             config_.stepSeconds - 1) /
            config_.stepSeconds + 1;

        if (!std::filesystem::create_directories(
            config_.outputDirectory
        ))
        {
            throw std::runtime_error(
                "Cannot create output directory"
            );
        }

        auto frameReport = openOutput(
            config_.outputDirectory / "frames.csv"
        );

        frameReport
            << "frame,offset_seconds,utc,"
            << "valid_objects,failed_objects,"
            << "uninitialized_objects,propagation_ms\n";

        std::ofstream positionOutput;

        if (config_.exportPositions)
        {
            static_assert(
                sizeof(double) == 8 &&
                std::numeric_limits<double>::is_iec559
            );

            static_assert(
                std::endian::native == std::endian::little
            );

            static_assert(sizeof(Position) == 24);

            const std::uint64_t requiredBytes =
                expectedFrames *
                objectCount *
                sizeof(Position);

            if (
                std::filesystem::space(
                    config_.outputDirectory
                ).available < requiredBytes
            )
            {
                throw std::runtime_error(
                    "Insufficient space for position export"
                );
            }

            positionOutput = openOutput(
                config_.outputDirectory / "positions.bin",
                std::ios::out | std::ios::binary
            );
        }

        // ========================================
        // 3. Initialize worker pool
        // ========================================

        ThreadPool pool(config_.workerCount);

        const std::size_t chunkSize =
            (objectCount + config_.workerCount - 1) /
            config_.workerCount;

        std::vector<std::future<void>> futures;

        futures.reserve(config_.workerCount);

        std::cout
            << "[INFO] Objects: "
            << objectCount << '\n'
            << "[INFO] Initialized: "
            << result.initializedObjects << '\n'
            << "[INFO] Workers: "
            << config_.workerCount << '\n'
            << "[INFO] Expected frames: "
            << expectedFrames << '\n';

        // ========================================
        // 4. Frame-based simulation
        // ========================================

        std::uint64_t offset = 0;

        for (;;)
        {
            const auto frameTime =
                config_.startUtc +
                std::chrono::seconds(
                    static_cast<std::int64_t>(offset)
                );

            const auto frameStart = Clock::now();

            futures.clear();

            // 각 작업은 서로 다른 인덱스 범위를 처리한다.

            for (
                std::size_t begin = 0;
                begin < objectCount;
                begin += chunkSize
            )
            {
                const std::size_t end =
                    std::min(
                        begin + chunkSize,
                        objectCount
                    );

                futures.push_back(
                    pool.submit(
                        [
                            &objects,
                            &positions,
                            &valid,
                            frameTime,
                            begin,
                            end
                        ]
                        {
                            for (
                                std::size_t i = begin;
                                i < end;
                                ++i
                            )
                            {
                                auto& object = objects[i];

                                valid[i] = 0;

                                positions[i] =
                                    invalidPosition();

                                if (!object.initialized)
                                {
                                    continue;
                                }

                                try
                                {
                                    const auto state =
                                        object.propagator
                                            .propagate(frameTime);

                                    positions[i] = {
                                        state.position.getX(),
                                        state.position.getY(),
                                        state.position.getZ()
                                    };

                                    valid[i] = 1;
                                }
                                catch (const std::bad_alloc&)
                                {
                                    throw;
                                }
                                catch (const std::exception&)
                                {
                                    ++object.failures;
                                }
                            }
                        }
                    )
                );
            }

            // 모든 스레드의 프레임 계산 완료 대기

            for (auto& future : futures)
            {
                future.get();
            }

            std::size_t validObjects = 0;

            for (const auto flag : valid)
            {
                validObjects += flag;
            }

            const std::size_t failedObjects =
                result.initializedObjects - validObjects;

            const double frameMs =
                elapsedMs(frameStart);

            result.propagationMs += frameMs;

            result.maxFrameMs = std::max(
                result.maxFrameMs,
                frameMs
            );

            result.propagationAttempts +=
                result.initializedObjects;

            result.successfulPropagations +=
                validObjects;

            result.failedPropagations +=
                failedObjects;

            // ====================================
            // 5. Export frame statistics
            // ====================================

            frameReport
                << result.frameCount << ','
                << offset << ','
                << TimeUtils::toISO8601(frameTime) << ','
                << validObjects << ','
                << failedObjects << ','
                << result.initializationFailures << ','
                << frameMs << '\n';

            // 선택적으로 한 프레임의 좌표를 파일에 기록한다.
            // 전체 프레임을 메모리에 누적하지 않는다.

            if (config_.exportPositions)
            {
                positionOutput.write(
                    reinterpret_cast<const char*>(
                        positions.data()
                    ),
                    static_cast<std::streamsize>(
                        positions.size() *
                        sizeof(Position)
                    )
                );
            }

            ++result.frameCount;

            if (
                result.frameCount == 1 ||
                result.frameCount % 100 == 0 ||
                offset == config_.durationSeconds
            )
            {
                std::cout
                    << "[FRAME] "
                    << result.frameCount
                    << " / "
                    << expectedFrames
                    << " | Valid: "
                    << validObjects
                    << " | Time: "
                    << frameMs
                    << " ms\n";
            }

            if (offset == config_.durationSeconds)
            {
                break;
            }

            offset = std::min(
                offset + config_.stepSeconds,
                config_.durationSeconds
            );
        }

        pool.shutdown();

        frameReport.close();

        if (config_.exportPositions)
        {
            positionOutput.close();
        }

        // ========================================
        // 6. Export object index and error counts
        // ========================================

        auto objectReport = openOutput(
            config_.outputDirectory / "objects.csv"
        );

        objectReport
            << "index,norad_id,initialized,"
            << "propagation_failures\n";

        for (
            std::size_t i = 0;
            i < objects.size();
            ++i
        )
        {
            const auto& object = objects[i];

            objectReport
                << i << ','
                << object.noradId << ','
                << (object.initialized ? 1 : 0) << ','
                << object.failures << '\n';
        }

        objectReport.close();

        // ========================================
        // 7. Calculate final metrics
        // ========================================

        result.totalElapsedMs =
            elapsedMs(totalStart);

        if (result.frameCount > 0)
        {
            result.meanFrameMs =
                result.propagationMs /
                static_cast<double>(
                    result.frameCount
                );
        }

        if (result.propagationMs > 0.0)
        {
            result.statesPerSecond =
                static_cast<double>(
                    result.successfulPropagations
                ) * 1000.0 /
                result.propagationMs;
        }

        if (result.totalElapsedMs > 0.0)
        {
            result.simulationSpeedRatio =
                static_cast<double>(
                    config_.durationSeconds
                ) * 1000.0 /
                result.totalElapsedMs;
        }

        writeSummary(config_, result);

        return result;
    }
}