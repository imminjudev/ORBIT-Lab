#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"
#include "astronomy/SolarPositionCalculator.hpp"
#include "astronomy/SatelliteDirectionCalculator.hpp"
#include "astronomy/TelescopePointing.hpp"
#include "astronomy/FOVGeometry.hpp"

#include "observation/Observer.hpp"
#include "optimization/ThreadPool.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <locale>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>
#include <cstdint>

using namespace orbit;

namespace
{
    using Clock = std::chrono::steady_clock;

    constexpr double MaximumFovDeg = 5.0;

    constexpr double MinimumTargetAltitude = 20.0;

    constexpr double MaximumSolarAltitude = -18.0;

    constexpr std::size_t BatchSize = 12;


    struct Object
    {
        int id{0};

        SGP4Propagator propagator;

        bool initialized{false};
    };


    struct Hit
    {
        std::size_t index;

        int noradId;

        double separationDeg;
    };


    struct PrefixStatistics
    {
        std::size_t objects{0};

        std::size_t valid{0};

        std::size_t aboveHorizon{0};
    };


    struct FrameResult
    {
        int offset{0};

        double targetAltitude{0.0};

        double solarAltitude{0.0};

        bool eligible{false};

        double elapsedMs{0.0};

        std::vector<PrefixStatistics> statistics;

        std::vector<Hit> hits;
    };


    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<
            double,
            std::milli
        >(
            Clock::now() - start
        ).count();
    }


    int parseInteger(
        const std::string& text,
        int maximum
    )
    {
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Invalid integer"
            );
        }

        const int value = std::stoi(text);

        if (value <= 0 || value > maximum)
        {
            throw std::invalid_argument(
                "Integer outside supported range"
            );
        }

        return value;
    }


    std::ofstream openOutput(
        const std::filesystem::path& path
    )
    {
        std::ofstream file(path);

        file.exceptions(
            std::ios::failbit |
            std::ios::badbit
        );

        file.imbue(
            std::locale::classic()
        );

        file << std::setprecision(17);

        return file;
    }


    // ============================================
    // 1. Analyze one observation timestamp
    // ============================================

    FrameResult analyzeFrame(
        const std::vector<Object>& objects,
        const std::vector<std::size_t>& sizes,
        const Observer& observer,
        const AstronomicalTarget& target,
        const TimeUtils::TimePoint& start,
        int offset
    )
    {
        const auto frameStart = Clock::now();

        FrameResult result;

        result.offset = offset;

        const auto time =
            start + std::chrono::seconds(offset);

        const auto& location =
            observer.getLocation();


        // 1-1. Target altitude and solar altitude.

        TargetVisibilityAnalyzer targetAnalyzer(
            TargetVisibilityConfig{
                MinimumTargetAltitude
            }
        );

        const auto visibility =
            targetAnalyzer.analyze(
                target,
                location.latitude,
                location.longitude,
                time
            );

        const auto solar =
            SolarPositionCalculator::observe(
                SolarPositionCalculator::calculate(
                    time
                ),
                location
            );

        result.targetAltitude =
            visibility.horizontal.altitudeDeg;

        result.solarAltitude =
            solar.elevation;

        result.eligible =

            result.targetAltitude
                >= MinimumTargetAltitude

            && result.solarAltitude
                <= MaximumSolarAltitude;


        // 1-2. Telescope pointing and circular FOV.

        const auto pointing =
            TelescopePointing::fromVisibility(
                visibility
            );

        const auto fov =
            FieldOfView::circular(
                MaximumFovDeg
            );

        std::size_t valid = 0;

        std::size_t aboveHorizon = 0;

        std::size_t nextSize = 0;


        // 1-3. Evaluate every catalog object once.

        for (
            std::size_t i = 0;
            i < objects.size();
            ++i
        )
        {
            const auto& object = objects[i];

            std::optional<SatelliteState> state;

            if (object.initialized)
            {
                try
                {
                    state.emplace(
                        object.propagator.propagate(
                            time
                        )
                    );
                }
                catch (const std::bad_alloc&)
                {
                    throw;
                }
                catch (const std::exception&)
                {
                    // Failed propagated state.
                    // Do not classify it as safe.
                }
            }

            if (state)
            {
                ++valid;

                const auto direction =
                    SatelliteDirectionCalculator::
                    calculate(
                        *state,
                        observer
                    );

                if (direction.isAboveHorizon())
                {
                    ++aboveHorizon;

                    if (result.eligible)
                    {
                        const auto containment =
                            FOVGeometry::evaluate(
                                fov,
                                pointing,
                                direction.meanOfDateUnitDirection,
                                0.0
                            );

                        if (containment.isContained())
                        {
                            result.hits.push_back({
                                i,
                                object.id,
                                containment.angularSeparationDeg
                            });
                        }
                    }
                }
            }


            // 1-4. Save nested subset statistics.

            if (
                nextSize < sizes.size() &&
                i + 1 == sizes[nextSize]
            )
            {
                result.statistics.push_back({
                    i + 1,
                    valid,
                    aboveHorizon
                });

                ++nextSize;
            }
        }

        result.elapsedMs =
            elapsedMs(frameStart);

        return result;
    }
}


// ============================================
// 2. Main benchmark
// ============================================

int main(int argc, char* argv[])
{
    try
    {
        if (argc != 6)
        {
            throw std::invalid_argument(
                "Usage: astronomy_benchmark_engine "
                "<omm_csv> <start_utc> "
                "<new_output_dir> "
                "<duration_seconds> <workers>"
            );
        }

        const auto totalStart =
            Clock::now();

        const auto start =
            TimeUtils::parseISO8601(
                argv[2]
            );

        const std::filesystem::path output =
            argv[3];

        const int duration =
            parseInteger(argv[4], 1800);

        const int workers =
            parseInteger(argv[5], 12);

        if (
            std::filesystem::exists(output)
        )
        {
            throw std::runtime_error(
                "Output directory already exists"
            );
        }


        // 3. Real observatory and target.

        const Observer observer(
            "Kitt Peak National Observatory",
            GeodeticCoordinate{
                31.9647777777778,
                -111.5995,
                2.062
            }
        );

        const AstronomicalTarget target(
            "M42",
            "Orion Nebula",
            TargetType::Nebula,
            TargetReferenceFrame::ICRS,
            EquatorialCoordinates{
                83.82,
                -5.3875,
                true
            }
        );


        // 4. Initialize the satellite catalog.

        std::vector<Object> objects;

        {
            const auto records =
                OMMParser::loadFromFile(
                    argv[1]
                );

            if (
                records.size() != 100 &&
                records.size() != 32652
            )
            {
                throw std::runtime_error(
                    "Unexpected dataset size"
                );
            }

            objects.resize(records.size());

            std::unordered_set<int> ids;

            ids.reserve(records.size());

            for (
                std::size_t i = 0;
                i < records.size();
                ++i
            )
            {
                auto& object = objects[i];

                object.id = records[i].noradId;

                if (!ids.insert(object.id).second)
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
                    object.initialized = false;
                }
            }
        }

        const std::vector<std::size_t> allSizes{
            100,
            1000,
            5000,
            10000,
            20000,
            32652
        };

        std::vector<std::size_t> sizes;

        for (const auto size : allSizes)
        {
            if (size <= objects.size())
            {
                sizes.push_back(size);
            }
        }

        std::filesystem::create_directories(
            output
        );

        auto frames = openOutput(
            output / "frames.csv"
        );

        auto hits = openOutput(
            output / "fov-hits.csv"
        );

        auto catalog = openOutput(
            output / "objects.csv"
        );

        frames

            << "offset_seconds,utc,objects,"
            << "valid_objects,above_horizon,"
            << "target_altitude_deg,"
            << "solar_altitude_deg,"
            << "eligible,frame_ms\n";

        hits

            << "offset_seconds,index,"
            << "norad_id,separation_deg\n";

        catalog

            << "index,norad_id,initialized\n";

        for (
            std::size_t i = 0;
            i < objects.size();
            ++i
        )
        {
            catalog

                << i << ','
                << objects[i].id << ','
                << (objects[i].initialized ? 1 : 0)
                << '\n';
        }

        catalog.close();


        // 5. Parallel frame-level evaluation.

        ThreadPool pool(
            static_cast<std::size_t>(workers)
        );

        std::uint64_t totalHits = 0;

        std::uint64_t totalValid = 0;

        std::uint64_t eligibleFrames = 0;

        double computeMs = 0.0;

        std::cout

            << "====================================\n"
            << " ORBIT-Lab Astronomy Benchmark\n"
            << "====================================\n"

            << "Objects: " << objects.size() << '\n'

            << "Frames: " << duration + 1 << '\n'

            << "Workers: " << workers << '\n';

        for (
            int base = 0;
            base <= duration;
            base += static_cast<int>(BatchSize)
        )
        {
            const int end = std::min(
                duration + 1,
                base + static_cast<int>(BatchSize)
            );

            std::vector<
                std::future<FrameResult>
            > futures;

            const auto batchStart =
                Clock::now();

            for (
                int offset = base;
                offset < end;
                ++offset
            )
            {
                futures.push_back(
                    pool.submit(
                        [
                            &objects,
                            &sizes,
                            &observer,
                            &target,
                            start,
                            offset
                        ]
                        {
                            return analyzeFrame(
                                objects,
                                sizes,
                                observer,
                                target,
                                start,
                                offset
                            );
                        }
                    )
                );
            }

            std::vector<FrameResult> results;

            results.reserve(futures.size());

            for (auto& future : futures)
            {
                results.push_back(
                    future.get()
                );
            }

            computeMs += elapsedMs(
                batchStart
            );


            // 6. Export frames in chronological order.

            for (const auto& frame : results)
            {
                const auto time =
                    start +
                    std::chrono::seconds(
                        frame.offset
                    );

                const auto utc =
                    TimeUtils::toISO8601(time);

                for (
                    const auto& stats :
                    frame.statistics
                )
                {
                    frames

                        << frame.offset << ','

                        << utc << ','

                        << stats.objects << ','

                        << stats.valid << ','

                        << stats.aboveHorizon << ','

                        << frame.targetAltitude << ','

                        << frame.solarAltitude << ','

                        << (frame.eligible ? 1 : 0) << ','

                        << frame.elapsedMs << '\n';
                }

                for (const auto& hit : frame.hits)
                {
                    hits

                        << frame.offset << ','

                        << hit.index << ','

                        << hit.noradId << ','

                        << hit.separationDeg << '\n';
                }

                totalHits += frame.hits.size();

                totalValid +=
                    frame.statistics.back().valid;

                eligibleFrames +=
                    frame.eligible ? 1 : 0;

                if (
                    frame.offset % 100 == 0 ||
                    frame.offset == duration
                )
                {
                    std::cout

                        << "[FRAME] "
                        << frame.offset + 1

                        << " / "
                        << duration + 1

                        << " | Valid: "
                        << frame.statistics.back().valid

                        << " | Hits: "
                        << frame.hits.size()

                        << " | Target altitude: "
                        << frame.targetAltitude

                        << " deg\n";
                }
            }
        }

        pool.shutdown();

        frames.close();

        hits.close();


        // 7. Export summary.

        auto summary = openOutput(
            output / "summary.json"
        );

        summary

            << "{\n"

            << "  \"objects\": "
            << objects.size() << ",\n"

            << "  \"frames\": "
            << duration + 1 << ",\n"

            << "  \"durationSeconds\": "
            << duration << ",\n"

            << "  \"stepSeconds\": 1,\n"

            << "  \"workers\": "
            << workers << ",\n"

            << "  \"eligibleFrames\": "
            << eligibleFrames << ",\n"

            << "  \"validStates\": "
            << totalValid << ",\n"

            << "  \"maximumFovHitOccurrences\": "
            << totalHits << ",\n"

            << "  \"computeMs\": "
            << computeMs << ",\n"

            << "  \"totalElapsedMs\": "
            << elapsedMs(totalStart) << "\n"

            << "}\n";

        summary.close();

        std::cout

            << "\nEligible frames: "
            << eligibleFrames << '\n'

            << "Total valid states: "
            << totalValid << '\n'

            << "FOV hit occurrences: "
            << totalHits << '\n'

            << "Compute: "
            << computeMs << " ms\n"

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