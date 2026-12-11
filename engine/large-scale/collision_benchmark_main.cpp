#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "optimization/SpatialGrid3D.hpp"
#include "optimization/SpatialHash3D.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <new>
#include <stdexcept>
#include <unordered_set>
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

    constexpr double RadiusKm = 100.0;

    constexpr std::uint64_t Duration = 86400;
    constexpr std::uint64_t Step = 3600;

    struct Object
    {
        int id{0};
        SGP4Propagator propagator;
        bool initialized{false};
    };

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

    std::uint64_t peakWorkingSet()
    {
#ifdef _WIN32
        PROCESS_MEMORY_COUNTERS memory{};

        memory.cb = static_cast<DWORD>(sizeof(memory));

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
        const std::filesystem::path& path
    )
    {
        std::ofstream file(path);

        file.exceptions(
            std::ios::failbit | std::ios::badbit
        );

        file.imbue(std::locale::classic());

        file << std::fixed << std::setprecision(12);

        return file;
    }

    bool samePairs(
        const SpatialSearchResult& a,
        const SpatialSearchResult& b
    )
    {
        if (a.pairs.size() != b.pairs.size())
        {
            return false;
        }

        for (std::size_t i = 0; i < a.pairs.size(); ++i)
        {
            const auto& x = a.pairs[i];
            const auto& y = b.pairs[i];

            if (
                x.primaryId != y.primaryId ||
                x.secondaryId != y.secondaryId ||
                !std::isfinite(x.distanceKm) ||
                !std::isfinite(y.distanceKm) ||
                std::abs(x.distanceKm - y.distanceKm)
                    > 1.0e-9
            )
            {
                return false;
            }
        }

        return true;
    }

    void validateSearch(
        const SpatialSearchResult& result,
        std::uint64_t possiblePairs
    )
    {
        if (
            result.distanceChecks > possiblePairs ||
            result.pairs.size() > result.distanceChecks
        )
        {
            throw std::runtime_error(
                "Invalid pair accounting"
            );
        }

        int previousPrimary = -1;
        int previousSecondary = -1;

        for (const auto& pair : result.pairs)
        {
            if (
                pair.primaryId >= pair.secondaryId ||
                !std::isfinite(pair.distanceKm) ||
                pair.distanceKm < 0.0 ||
                pair.distanceKm > RadiusKm
            )
            {
                throw std::runtime_error(
                    "Invalid proximity pair"
                );
            }

            if (
                pair.primaryId < previousPrimary ||
                (
                    pair.primaryId == previousPrimary &&
                    pair.secondaryId <= previousSecondary
                )
            )
            {
                throw std::runtime_error(
                    "Duplicate or unsorted pair"
                );
            }

            previousPrimary = pair.primaryId;
            previousSecondary = pair.secondaryId;
        }
    }
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 4)
        {
            throw std::invalid_argument(
                "Usage: collision_benchmark_engine "
                "<omm_csv> <start_utc> <new_output_dir>"
            );
        }

        const auto totalStart = Clock::now();

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const std::filesystem::path output = argv[3];

        if (std::filesystem::exists(output))
        {
            throw std::runtime_error(
                "Output directory already exists"
            );
        }

        std::vector<Object> objects;

        std::size_t initializationFailures = 0;

        // 1. Load and initialize orbital elements.

        const auto initStart = Clock::now();

        {
            const auto records =
                OMMParser::loadFromFile(argv[1]);

            if (
                records.size() < 2 ||
                records.size() > 100000
            )
            {
                throw std::runtime_error(
                    "Unsupported object count"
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
            elapsedMs(initStart);

        if (
            objects.size() - initializationFailures < 2
        )
        {
            throw std::runtime_error(
                "Insufficient initialized objects"
            );
        }

        std::filesystem::create_directories(output);

        auto frames = openOutput(output / "frames.csv");

        auto hits = openOutput(output / "proximity-pairs.csv");

        auto failures = openOutput(output / "failures.csv");

        frames
            << "offset_seconds,utc,valid_objects,"
            << "failed_objects,possible_pairs,"
            << "propagation_ms,"
            << "grid_ms,hash_ms,brute_ms,"
            << "grid_checks,hash_checks,brute_checks,"
            << "grid_cells,hash_cells,"
            << "grid_lookups,hash_lookups,"
            << "grid_hits,hash_hits,brute_hits,"
            << "grid_hash_match,brute_match\n";

        hits
            << "offset_seconds,primary_id,"
            << "secondary_id,distance_km\n";

        failures
            << "offset_seconds,norad_id,stage\n";

        std::vector<SpatialPoint> points;

        points.reserve(objects.size());

        bool allMatched = true;

        std::cout
            << "====================================\n"
            << " ORBIT-Lab Collision Benchmark\n"
            << "====================================\n"
            << "Objects: " << objects.size() << '\n'
            << "Radius: " << RadiusKm << " km\n";

        // 2. Generate identical snapshots for all methods.

        for (
            std::uint64_t offset = 0;
            offset <= Duration;
            offset += Step
        )
        {
            const auto timestamp =
                start + std::chrono::seconds(
                    static_cast<std::int64_t>(offset)
                );

            points.clear();

            const auto propagationStart = Clock::now();

            for (const auto& object : objects)
            {
                if (!object.initialized)
                {
                    continue;
                }

                try
                {
                    const auto state =
                        object.propagator.propagate(
                            timestamp
                        );

                    points.push_back({
                        object.id,
                        state.position
                    });
                }
                catch (const std::bad_alloc&)
                {
                    throw;
                }
                catch (const std::exception&)
                {
                    failures
                        << offset << ','
                        << object.id
                        << ",PROPAGATION\n";
                }
            }

            const double propagationMs =
                elapsedMs(propagationStart);

            if (points.size() < 2)
            {
                throw std::runtime_error(
                    "Insufficient valid snapshot points"
                );
            }

            const auto possiblePairs =
                pairCount(points.size());

            // 3. Spatial Grid (ordered map).

            SpatialSearchResult gridResult;

            std::size_t gridCells = 0;

            const auto gridStart = Clock::now();

            {
                SpatialGrid3D grid(points, RadiusKm);

                gridResult = grid.findPairs(RadiusKm);

                gridCells =
                    grid.getStatistics().occupiedCells;
            }

            const double gridMs = elapsedMs(gridStart);

            // 4. Spatial Hash (unordered map).

            SpatialSearchResult hashResult;

            std::size_t hashCells = 0;

            const auto hashStart = Clock::now();

            {
                SpatialHash3D hash(
                    points,
                    RadiusKm,
                    0.75f
                );

                hashResult = hash.findPairs(RadiusKm);

                hashCells =
                    hash.getStatistics().occupiedCells;
            }

            const double hashMs = elapsedMs(hashStart);

            validateSearch(gridResult, possiblePairs);
            validateSearch(hashResult, possiblePairs);

            const bool gridHashMatch =
                samePairs(gridResult, hashResult);

            allMatched &= gridHashMatch;

            // 5. Brute-force audit at 0h, 12h and 24h.

            const bool audit =
                offset == 0 ||
                offset == Duration / 2 ||
                offset == Duration;

            SpatialSearchResult bruteResult;

            double bruteMs = 0.0;

            bool bruteMatch = false;

            if (audit)
            {
                std::cout
                    << "[AUDIT] "
                    << offset / 3600
                    << "h | "
                    << possiblePairs
                    << " pairs"
                    << std::endl;

                const auto bruteStart = Clock::now();

                bruteResult =
                    SpatialGrid3D::bruteForce(
                        points,
                        RadiusKm
                    );

                bruteMs = elapsedMs(bruteStart);

                validateSearch(
                    bruteResult,
                    possiblePairs
                );

                if (
                    bruteResult.distanceChecks !=
                    possiblePairs
                )
                {
                    throw std::runtime_error(
                        "Incomplete brute-force audit"
                    );
                }

                bruteMatch =
                    samePairs(bruteResult, gridResult) &&
                    samePairs(bruteResult, hashResult);

                allMatched &= bruteMatch;
            }

            // 6. Export frame statistics.

            frames
                << offset << ','
                << TimeUtils::toISO8601(timestamp) << ','
                << points.size() << ','
                << objects.size() - points.size() << ','
                << possiblePairs << ','
                << propagationMs << ','
                << gridMs << ','
                << hashMs << ',';

            if (audit)
            {
                frames << bruteMs;
            }

            frames
                << ','
                << gridResult.distanceChecks << ','
                << hashResult.distanceChecks << ',';

            if (audit)
            {
                frames << bruteResult.distanceChecks;
            }

            frames
                << ','
                << gridCells << ','
                << hashCells << ','
                << gridResult.cellLookups << ','
                << hashResult.cellLookups << ','
                << gridResult.pairs.size() << ','
                << hashResult.pairs.size() << ',';

            if (audit)
            {
                frames << bruteResult.pairs.size();
            }

            frames
                << ','
                << (gridHashMatch ? 1 : 0)
                << ',';

            if (audit)
            {
                frames << (bruteMatch ? 1 : 0);
            }

            frames << '\n';

            // 7. Store proximity candidates.
            // A pair may occur in more than one frame.

            for (const auto& pair : hashResult.pairs)
            {
                hits
                    << offset << ','
                    << pair.primaryId << ','
                    << pair.secondaryId << ','
                    << pair.distanceKm << '\n';
            }

            std::cout
                << "[FRAME] "
                << offset / 3600
                << "h | Valid: "
                << points.size()
                << " | Hits: "
                << hashResult.pairs.size()
                << " | Hash: "
                << hashMs
                << " ms | Match: "
                << (gridHashMatch ? "YES" : "NO")
                << '\n';
        }

        for (const auto& object : objects)
        {
            if (!object.initialized)
            {
                failures
                    << ','
                    << object.id
                    << ",INITIALIZATION\n";
            }
        }

        frames.close();
        hits.close();
        failures.close();

        // 8. Process-wide memory and timing statistics.

        auto summary = openOutput(output / "summary.json");

        summary
            << "{\n"

            << "  \"objects\": "
            << objects.size() << ",\n"

            << "  \"initializationFailures\": "
            << initializationFailures << ",\n"

            << "  \"initializationMs\": "
            << initializationMs << ",\n"

            << "  \"radiusKm\": "
            << RadiusKm << ",\n"

            << "  \"durationSeconds\": "
            << Duration << ",\n"

            << "  \"stepSeconds\": "
            << Step << ",\n"

            << "  \"totalElapsedMs\": "
            << elapsedMs(totalStart) << ",\n"

            << "  \"peakWorkingSetBytes\": ";

        const auto peak = peakWorkingSet();

        if (peak > 0)
        {
            summary << peak;
        }
        else
        {
            summary << "null";
        }

        summary
            << ",\n"

            << "  \"allResultsMatched\": "
            << (allMatched ? "true" : "false")

            << "\n}\n";

        summary.close();

        std::cout
            << "RESULT: "
            << (allMatched ? "MATCHED" : "MISMATCH")
            << '\n';

        return allMatched ? 0 : 2;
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