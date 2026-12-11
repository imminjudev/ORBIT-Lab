#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "optimization/SpatialHash3D.hpp"
#include "optimization/ThreadPool.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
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

using namespace orbit;

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t BatchSize = 12;

    struct Object
    {
        int id{0};

        SGP4Propagator propagator;

        bool initialized{false};
    };

    struct FrameResult
    {
        std::uint32_t offset{0};

        std::size_t validObjects{0};

        std::uint64_t possiblePairs{0};

        SpatialSearchResult search;

        std::vector<int> failedIds;

        double maxSpeedKmS{0.0};

        double elapsedMs{0.0};
    };

    struct WirePair
    {
        std::int32_t primaryId;
        std::int32_t secondaryId;

        double distanceKm;
    };

    static_assert(sizeof(WirePair) == 16);
    static_assert(offsetof(WirePair, distanceKm) == 8);

    static_assert(sizeof(double) == 8);

    static_assert(
        std::numeric_limits<double>::is_iec559
    );

    static_assert(
        std::endian::native == std::endian::little
    );

    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<double, std::milli>(
            Clock::now() - start
        ).count();
    }

    std::uint64_t pairCount(std::uint64_t n)
    {
        return n < 2 ? 0 : n * (n - 1) / 2;
    }

    std::uint64_t parseInteger(
        const std::string& text,
        std::uint64_t maximum
    )
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Invalid positive integer"
            );
        }

        const auto value = std::stoull(text);

        if (value == 0 || value > maximum)
        {
            throw std::invalid_argument(
                "Integer outside supported range"
            );
        }

        return value;
    }

    double parseRadius(const std::string& text)
    {
        std::size_t consumed = 0;

        const double value =
            std::stod(text, &consumed);

        if (
            consumed != text.size() ||
            !std::isfinite(value) ||
            value < 0.001 ||
            value > 1000.0
        )
        {
            throw std::invalid_argument(
                "Invalid search radius"
            );
        }

        return value;
    }

    std::uint64_t peakWorkingSet()
    {
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS memory{};

        memory.cb =
            static_cast<DWORD>(sizeof(memory));

        if (GetProcessMemoryInfo(
            GetCurrentProcess(),
            &memory,
            memory.cb
        ))
        {
            return static_cast<std::uint64_t>(
                memory.PeakWorkingSetSize
            );
        }
#endif
        return 0;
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

        output << std::fixed << std::setprecision(12);

        return output;
    }

    template<typename T>
    void writeValue(
        std::ofstream& output,
        const T& value
    )
    {
        output.write(
            reinterpret_cast<const char*>(&value),
            sizeof(T)
        );
    }

    // Process one independent simulation frame.

    FrameResult analyzeFrame(
        const std::vector<Object>& objects,
        const TimeUtils::TimePoint& start,
        std::uint32_t offset,
        double radiusKm
    )
    {
        const auto frameStart = Clock::now();

        FrameResult result;

        result.offset = offset;

        const auto timestamp =
            start + std::chrono::seconds(offset);

        std::vector<SpatialPoint> points;

        points.reserve(objects.size());

        for (const auto& object : objects)
        {
            if (!object.initialized)
            {
                result.failedIds.push_back(object.id);

                continue;
            }

            try
            {
                const auto state =
                    object.propagator.propagate(timestamp);

                points.push_back({
                    object.id,
                    state.position
                });

                const double speed = std::hypot(
                    state.velocity.getX(),
                    state.velocity.getY(),
                    state.velocity.getZ()
                );

                result.maxSpeedKmS = std::max(
                    result.maxSpeedKmS,
                    speed
                );
            }
            catch (const std::bad_alloc&)
            {
                throw;
            }
            catch (const std::exception&)
            {
                result.failedIds.push_back(object.id);
            }
        }

        if (points.size() < 2)
        {
            throw std::runtime_error(
                "Insufficient valid frame objects"
            );
        }

        result.validObjects = points.size();

        result.possiblePairs =
            pairCount(points.size());

        {
            SpatialHash3D hash(
                points,
                radiusKm,
                0.75f
            );

            result.search =
                hash.findPairs(radiusKm);
        }

        if (
            result.search.distanceChecks
                > result.possiblePairs ||
            result.search.pairs.size()
                > result.search.distanceChecks
        )
        {
            throw std::runtime_error(
                "Invalid pair accounting"
            );
        }

        result.elapsedMs = elapsedMs(frameStart);

        return result;
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 8)
        {
            throw std::invalid_argument(
                "Usage: parallel_collision_engine "
                "<omm_csv> <start_utc> "
                "<new_output_dir> "
                "<duration_seconds> "
                "<step_seconds> "
                "<workers> <radius_km>"
            );
        }

        const auto totalStart = Clock::now();

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const std::filesystem::path output = argv[3];

        const auto duration =
            static_cast<std::uint32_t>(
                parseInteger(argv[4], 86400)
            );

        const auto step =
            static_cast<std::uint32_t>(
                parseInteger(argv[5], 86400)
            );

        const auto workers =
            static_cast<std::size_t>(
                parseInteger(argv[6], BatchSize)
            );

        const double radius =
            parseRadius(argv[7]);

        if (
            step > duration ||
            duration % step != 0
        )
        {
            throw std::invalid_argument(
                "Duration must be divisible by step"
            );
        }

        if (std::filesystem::exists(output))
        {
            throw std::runtime_error(
                "Output directory already exists"
            );
        }

        const std::uint32_t frameCount =
            duration / step + 1;

        // 1. Load immutable SGP4 object catalog.

        const auto initializationStart = Clock::now();

        std::vector<Object> objects;

        std::size_t initializationFailures = 0;

        {
            const auto records =
                OMMParser::loadFromFile(argv[1]);

            if (
                records.size() < 2 ||
                records.size() > 100000
            )
            {
                throw std::runtime_error(
                    "Unsupported catalog size"
                );
            }

            objects.resize(records.size());

            std::unordered_set<int> identifiers;

            identifiers.reserve(records.size());

            for (
                std::size_t i = 0;
                i < records.size();
                ++i
            )
            {
                auto& object = objects[i];

                object.id = records[i].noradId;

                if (!identifiers.insert(object.id).second)
                {
                    throw std::runtime_error(
                        "Duplicate NORAD ID"
                    );
                }

                try
                {
                    object.propagator.initialize(
                        records[i]
                    );

                    object.initialized = true;
                }
                catch (const std::bad_alloc&)
                {
                    throw;
                }
                catch (const std::exception&)
                {
                    ++initializationFailures;
                }
            }
        }

        const double initializationMs =
            elapsedMs(initializationStart);

        std::filesystem::create_directories(output);

        auto frames = openOutput(
            output / "frames.csv"
        );

        auto pairs = openOutput(
            output / "pairs.bin",
            std::ios::out | std::ios::binary
        );

        auto failures = openOutput(
            output / "failures.csv"
        );

        frames
            << "offset_seconds,utc,valid_objects,"
            << "failed_objects,possible_pairs,"
            << "distance_checks,hits,"
            << "max_speed_km_s,frame_ms\n";

        failures
            << "offset_seconds,norad_id\n";

        std::vector<WirePair> wireBuffer;

        std::uint64_t totalPossiblePairs = 0;
        std::uint64_t totalDistanceChecks = 0;
        std::uint64_t totalHits = 0;
        std::uint64_t totalFailedStates = 0;

        double totalComputeMs = 0.0;
        double maximumSpeedKmS = 0.0;

        // 2. Create persistent worker pool.

        ThreadPool pool(workers);

        std::vector<std::future<FrameResult>> futures;

        futures.reserve(BatchSize);

        std::cout
            << "====================================\n"
            << " ORBIT-Lab Parallel Collision\n"
            << "====================================\n"
            << "Objects: " << objects.size() << '\n'
            << "Frames: " << frameCount << '\n'
            << "Workers: " << workers << '\n'
            << "Radius: " << radius << " km\n";

        // 3. Process bounded batches of frames.
        // Batch size remains identical for all worker counts.

        for (
            std::uint32_t base = 0;
            base < frameCount;
            base += static_cast<std::uint32_t>(BatchSize)
        )
        {
            const auto end = std::min(
                frameCount,
                base + static_cast<std::uint32_t>(BatchSize)
            );

            const auto batchStart = Clock::now();

            futures.clear();

            for (
                std::uint32_t index = base;
                index < end;
                ++index
            )
            {
                const std::uint32_t offset =
                    index * step;

                futures.push_back(
                    pool.submit(
                        [&objects, start, offset, radius]
                        {
                            return analyzeFrame(
                                objects,
                                start,
                                offset,
                                radius
                            );
                        }
                    )
                );
            }

            // Collect in chronological order regardless
            // of actual worker completion order.

            std::vector<FrameResult> batch;

            batch.reserve(futures.size());

            for (auto& future : futures)
            {
                batch.push_back(future.get());
            }

            totalComputeMs += elapsedMs(batchStart);

            // 4. Export outside the computation timer.

            for (const auto& frame : batch)
            {
                const auto timestamp =
                    start +
                    std::chrono::seconds(frame.offset);

                const auto hitCount =
                    static_cast<std::uint64_t>(
                        frame.search.pairs.size()
                    );

                totalPossiblePairs +=
                    frame.possiblePairs;

                totalDistanceChecks +=
                    frame.search.distanceChecks;

                totalHits += hitCount;

                totalFailedStates +=
                    frame.failedIds.size();

                maximumSpeedKmS = std::max(
                    maximumSpeedKmS,
                    frame.maxSpeedKmS
                );

                frames
                    << frame.offset << ','
                    << TimeUtils::toISO8601(timestamp) << ','
                    << frame.validObjects << ','
                    << frame.failedIds.size() << ','
                    << frame.possiblePairs << ','
                    << frame.search.distanceChecks << ','
                    << hitCount << ','
                    << frame.maxSpeedKmS << ','
                    << frame.elapsedMs << '\n';

                for (const int id : frame.failedIds)
                {
                    failures
                        << frame.offset << ','
                        << id << '\n';
                }

                // Binary frame header:
                // uint32 offset, uint64 pair count.

                writeValue(pairs, frame.offset);
                writeValue(pairs, hitCount);

                wireBuffer.clear();

                wireBuffer.reserve(
                    frame.search.pairs.size()
                );

                for (
                    const auto& pair :
                    frame.search.pairs
                )
                {
                    wireBuffer.push_back({
                        static_cast<std::int32_t>(
                            pair.primaryId
                        ),
                        static_cast<std::int32_t>(
                            pair.secondaryId
                        ),
                        pair.distanceKm
                    });
                }

                if (!wireBuffer.empty())
                {
                    pairs.write(
                        reinterpret_cast<const char*>(
                            wireBuffer.data()
                        ),
                        static_cast<std::streamsize>(
                            wireBuffer.size()
                            * sizeof(WirePair)
                        )
                    );
                }

                const auto index =
                    frame.offset / step + 1;

                if (
                    index == 1 ||
                    index % 100 == 0 ||
                    index == frameCount
                )
                {
                    std::cout
                        << "[FRAME] "
                        << index << " / " << frameCount

                        << " | Valid: "
                        << frame.validObjects

                        << " | Hits: "
                        << hitCount

                        << " | Task: "
                        << frame.elapsedMs
                        << " ms\n";
                }
            }
        }

        pool.shutdown();

        frames.close();
        pairs.close();
        failures.close();

        const auto peak = peakWorkingSet();

        const double totalElapsedMs =
            elapsedMs(totalStart);

        // 5. Export experiment summary.

        auto summary = openOutput(
            output / "summary.json"
        );

        summary
            << "{\n"
            << "  \"objects\": "
            << objects.size() << ",\n"

            << "  \"workers\": "
            << workers << ",\n"

            << "  \"batchSize\": "
            << BatchSize << ",\n"

            << "  \"frames\": "
            << frameCount << ",\n"

            << "  \"durationSeconds\": "
            << duration << ",\n"

            << "  \"stepSeconds\": "
            << step << ",\n"

            << "  \"radiusKm\": "
            << radius << ",\n"

            << "  \"initializationFailures\": "
            << initializationFailures << ",\n"

            << "  \"initializationMs\": "
            << initializationMs << ",\n"

            << "  \"failedStates\": "
            << totalFailedStates << ",\n"

            << "  \"possiblePairs\": "
            << totalPossiblePairs << ",\n"

            << "  \"distanceChecks\": "
            << totalDistanceChecks << ",\n"

            << "  \"hits\": "
            << totalHits << ",\n"

            << "  \"maxSpeedKmS\": "
            << maximumSpeedKmS << ",\n"

            << "  \"totalComputeMs\": "
            << totalComputeMs << ",\n"

            << "  \"totalElapsedMs\": "
            << totalElapsedMs << ",\n"

            << "  \"peakWorkingSetBytes\": ";

        if (peak > 0)
        {
            summary << peak;
        }
        else
        {
            summary << "null";
        }

        summary << "\n}\n";

        summary.close();

        std::cout
            << "\nCompute: "
            << totalComputeMs << " ms\n"

            << "Total elapsed: "
            << totalElapsedMs << " ms\n"

            << "Detected occurrences: "
            << totalHits << '\n'

            << "Failed states: "
            << totalFailedStates << '\n'

            << "RESULT: COMPLETED\n";

        return 0;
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