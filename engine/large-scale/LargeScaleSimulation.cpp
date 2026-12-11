#include "LargeScaleSimulation.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "optimization/ThreadPool.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "Psapi.lib")
#endif
#endif

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using Position = std::array<double, 3>;

        constexpr std::size_t MaxObjects = 100000;

        constexpr std::uint64_t MaxDurationSeconds =
            72 * 3600;

        struct Failure
        {
            std::uint64_t offset{0};
            std::string message;
        };

        struct ObjectSlot
        {
            int noradId{0};

            SGP4Propagator propagator;

            bool initialized{false};

            std::uint64_t failures{0};

            std::unique_ptr<Failure> firstError;
        };

        struct ExtendedMetrics
        {
            double p50FrameMs{0.0};
            double p95FrameMs{0.0};
            double p99FrameMs{0.0};

            std::size_t affectedObjects{0};

            std::uint64_t peakWorkingSetBytes{0};

            std::size_t chunkSize{0};

            std::size_t chunksPerFrame{0};
        };

        double elapsedMs(Clock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();
        }

        Position invalidPosition()
        {
            const double nan =
                std::numeric_limits<double>::quiet_NaN();

            return { nan, nan, nan };
        }

        std::uint64_t getPeakWorkingSet()
        {
#ifdef _WIN32
            PROCESS_MEMORY_COUNTERS memory{};

            memory.cb = static_cast<DWORD>(
                sizeof(memory)
            );

            if (GetProcessMemoryInfo(
                GetCurrentProcess(),
                &memory,
                static_cast<DWORD>(sizeof(memory))
            ))
            {
                return static_cast<std::uint64_t>(
                    memory.PeakWorkingSetSize
                );
            }
#endif
            return 0;
        }

        double percentile(
            const std::vector<double>& sorted,
            double probability
        )
        {
            if (sorted.empty())
            {
                return 0.0;
            }

            const double index =
                probability *
                static_cast<double>(sorted.size() - 1);

            const auto lower =
                static_cast<std::size_t>(
                    std::floor(index)
                );

            const auto upper =
                static_cast<std::size_t>(
                    std::ceil(index)
                );

            const double fraction =
                index - static_cast<double>(lower);

            return sorted[lower] +
                fraction *
                (sorted[upper] - sorted[lower]);
        }

        std::string escapeCsv(const std::string& value)
        {
            std::string output = "\"";

            for (const char ch : value)
            {
                if (ch == '"')
                {
                    output += "\"\"";
                }
                else if (ch == '\r' || ch == '\n')
                {
                    output += ' ';
                }
                else
                {
                    output += ch;
                }
            }

            output += '"';

            return output;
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

        void rememberError(
            ObjectSlot& object,
            std::uint64_t offset,
            const std::string& message
        )
        {
            if (!object.firstError)
            {
                object.firstError =
                    std::make_unique<Failure>(
                        Failure{offset, message}
                    );
            }
        }

        void validateConfig(const LargeScaleConfig& config)
        {
            if (
                config.durationSeconds == 0 ||
                config.durationSeconds > MaxDurationSeconds
            )
            {
                throw std::invalid_argument(
                    "Invalid simulation duration"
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
            const LargeScaleResult& result,
            const ExtendedMetrics& extended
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

                << "  \"schemaVersion\": \"1.1.0\",\n"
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

                << "  \"chunkSize\": "
                << extended.chunkSize << ",\n"

                << "  \"chunksPerFrame\": "
                << extended.chunksPerFrame << ",\n"

                << "  \"totalObjects\": "
                << result.totalObjects << ",\n"

                << "  \"initializedObjects\": "
                << result.initializedObjects << ",\n"

                << "  \"initializationFailures\": "
                << result.initializationFailures << ",\n"

                << "  \"affectedObjects\": "
                << extended.affectedObjects << ",\n"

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

                << "  \"p50FrameMs\": "
                << extended.p50FrameMs << ",\n"

                << "  \"p95FrameMs\": "
                << extended.p95FrameMs << ",\n"

                << "  \"p99FrameMs\": "
                << extended.p99FrameMs << ",\n"

                << "  \"maxFrameMs\": "
                << result.maxFrameMs << ",\n"

                << "  \"statesPerSecond\": "
                << result.statesPerSecond << ",\n"

                << "  \"simulationSpeedRatio\": "
                << result.simulationSpeedRatio << ",\n"

                << "  \"workingPayloadBytes\": "
                << result.workingPayloadBytes << ",\n"

                << "  \"peakWorkingSetBytes\": ";

            if (extended.peakWorkingSetBytes > 0)
            {
                output << extended.peakWorkingSetBytes;
            }
            else
            {
                output << "null";
            }

            output
                << ",\n"

                << "  \"positionsExported\": "
                << (
                    config.exportPositions
                        ? "true"
                        : "false"
                )
                << ",\n"

                << "  \"completeCoverage\": "
                << (
                    completeCoverage
                        ? "true"
                        : "false"
                )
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
        ExtendedMetrics extended;

        std::vector<ObjectSlot> objects;

        // 1. Load and initialize orbital elements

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

            for (std::size_t i = 0; i < records.size(); ++i)
            {
                auto& object = objects[i];

                object.noradId = records[i].noradId;

                if (!identifiers.insert(object.noradId).second)
                {
                    throw std::runtime_error(
                        "Duplicate NORAD ID"
                    );
                }

                try
                {
                    object.propagator.initialize(records[i]);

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

                    rememberError(
                        object,
                        0,
                        error.what()
                    );
                }
            }
        }

        if (result.initializedObjects == 0)
        {
            throw std::runtime_error(
                "No initialized objects"
            );
        }

        result.initializationMs =
            elapsedMs(initializationStart);

        // 2. Allocate reusable buffers

        const std::size_t objectCount = objects.size();

        const std::uint64_t expectedFrames =
            (config_.durationSeconds +
             config_.stepSeconds - 1) /
            config_.stepSeconds + 1;

        // metrics 모드에서는 위치 배열을 할당하지 않는다.

        std::vector<Position> positions(
            config_.exportPositions ? objectCount : 0
        );

        std::vector<double> frameTimes;

        frameTimes.reserve(
            static_cast<std::size_t>(expectedFrames)
        );

        result.workingPayloadBytes =
            objects.capacity() * sizeof(ObjectSlot) +
            positions.capacity() * sizeof(Position) +
            frameTimes.capacity() * sizeof(double);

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
                static_cast<std::uint64_t>(objectCount) *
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

        // 3. Initialize thread pool and workload blocks

        ThreadPool pool(config_.workerCount);

        const std::size_t targetChunks =
            std::min(
                objectCount,
                config_.workerCount == 1
                    ? std::size_t{1}
                    : config_.workerCount * 4
            );

        const std::size_t chunkSize =
            (objectCount + targetChunks - 1) /
            targetChunks;

        extended.chunkSize = chunkSize;

        extended.chunksPerFrame =
            (objectCount + chunkSize - 1) /
            chunkSize;

        std::vector<std::future<std::size_t>> futures;

        futures.reserve(extended.chunksPerFrame);

        std::cout
            << "[INFO] Objects: "
            << objectCount << '\n'

            << "[INFO] Initialized: "
            << result.initializedObjects << '\n'

            << "[INFO] Workers: "
            << config_.workerCount << '\n'

            << "[INFO] Chunks per frame: "
            << extended.chunksPerFrame << '\n'

            << "[INFO] Expected frames: "
            << expectedFrames << '\n';

        // 4. Frame-based propagation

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

            // 각 작업 블록은 서로 다른 객체 범위를 처리한다.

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
                            frameTime,
                            offset,
                            begin,
                            end
                        ]() -> std::size_t
                        {
                            std::size_t successes = 0;

                            for (
                                std::size_t i = begin;
                                i < end;
                                ++i
                            )
                            {
                                auto& object = objects[i];

                                if (!object.initialized)
                                {
                                    if (!positions.empty())
                                    {
                                        positions[i] =
                                            invalidPosition();
                                    }

                                    continue;
                                }

                                try
                                {
                                    const auto state =
                                        object.propagator
                                            .propagate(frameTime);

                                    if (!positions.empty())
                                    {
                                        positions[i] = {
                                            state.position.getX(),
                                            state.position.getY(),
                                            state.position.getZ()
                                        };
                                    }

                                    ++successes;
                                }
                                catch (const std::bad_alloc&)
                                {
                                    throw;
                                }
                                catch (const std::exception& error)
                                {
                                    ++object.failures;

                                    rememberError(
                                        object,
                                        offset,
                                        error.what()
                                    );

                                    if (!positions.empty())
                                    {
                                        positions[i] =
                                            invalidPosition();
                                    }
                                }
                            }

                            return successes;
                        }
                    )
                );
            }

            // 별도 valid 배열 대신 블록별 성공 횟수를 합산한다.

            std::size_t validObjects = 0;

            for (auto& future : futures)
            {
                validObjects += future.get();
            }

            const double frameMs =
                elapsedMs(frameStart);

            frameTimes.push_back(frameMs);

            const std::size_t failedObjects =
                result.initializedObjects - validObjects;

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

            frameReport
                << result.frameCount << ','
                << offset << ','
                << TimeUtils::toISO8601(frameTime) << ','
                << validObjects << ','
                << failedObjects << ','
                << result.initializationFailures << ','
                << frameMs << '\n';

            if (config_.exportPositions)
            {
                positionOutput.write(
                    reinterpret_cast<const char*>(
                        positions.data()
                    ),
                    static_cast<std::streamsize>(
                        positions.size() * sizeof(Position)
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

        // 5. Export object statistics and diagnostics

        auto objectReport = openOutput(
            config_.outputDirectory / "objects.csv"
        );

        auto failureReport = openOutput(
            config_.outputDirectory / "failures.csv"
        );

        objectReport
            << "index,norad_id,initialized,"
            << "propagation_failures\n";

        failureReport
            << "norad_id,stage,propagation_failures,"
            << "first_failure_utc,first_error\n";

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

            if (!object.firstError)
            {
                continue;
            }

            ++extended.affectedObjects;

            std::string failureUtc;

            if (object.initialized)
            {
                failureUtc = TimeUtils::toISO8601(
                    config_.startUtc +
                    std::chrono::seconds(
                        static_cast<std::int64_t>(
                            object.firstError->offset
                        )
                    )
                );
            }

            failureReport
                << object.noradId << ','

                << (
                    object.initialized
                        ? "PROPAGATION"
                        : "INITIALIZATION"
                )
                << ','

                << object.failures << ','

                << failureUtc << ','

                << escapeCsv(
                    object.firstError->message
                )
                << '\n';
        }

        objectReport.close();
        failureReport.close();

        // 6. Calculate final performance statistics

        std::sort(
            frameTimes.begin(),
            frameTimes.end()
        );

        extended.p50FrameMs =
            percentile(frameTimes, 0.50);

        extended.p95FrameMs =
            percentile(frameTimes, 0.95);

        extended.p99FrameMs =
            percentile(frameTimes, 0.99);

        extended.peakWorkingSetBytes =
            getPeakWorkingSet();

        result.totalElapsedMs =
            elapsedMs(totalStart);

        if (result.frameCount > 0)
        {
            result.meanFrameMs =
                result.propagationMs /
                static_cast<double>(result.frameCount);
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

        writeSummary(config_, result, extended);

        std::cout
            << "\n[EXTENDED METRICS]\n"

            << "P50 Frame: "
            << extended.p50FrameMs << " ms\n"

            << "P95 Frame: "
            << extended.p95FrameMs << " ms\n"

            << "P99 Frame: "
            << extended.p99FrameMs << " ms\n"

            << "Affected Objects: "
            << extended.affectedObjects << '\n'

            << "Peak Working Set: ";

        if (extended.peakWorkingSetBytes > 0)
        {
            std::cout
                << static_cast<double>(
                    extended.peakWorkingSetBytes
                ) / (1024.0 * 1024.0)
                << " MiB\n";
        }
        else
        {
            std::cout << "Unavailable\n";
        }

        return result;
    }
}