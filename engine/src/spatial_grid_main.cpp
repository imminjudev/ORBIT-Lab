#include "optimization/SpatialGrid3D.hpp"
#include "optimization/SatelliteStateCache.hpp"

#include "satellite/OMMParser.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace orbit;

namespace
{
    using Clock = std::chrono::steady_clock;

    // --------------------------------
    // 1. 실행 시간 측정
    // --------------------------------

    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<double, std::milli>(
            Clock::now() - start
        ).count();
    }

    // --------------------------------
    // 2. 명령줄 인자 검증
    // --------------------------------

    double positive(const std::string& text)
    {
        std::size_t consumed = 0;

        const double value =
            std::stod(text, &consumed);

        if (consumed != text.size() ||
            !std::isfinite(value) ||
            value <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid positive number: " + text
            );
        }

        return value;
    }

    std::size_t integer(
        const std::string& text,
        std::size_t minimum,
        std::size_t maximum
    )
    {
        if (text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos)
        {
            throw std::invalid_argument(
                "Invalid integer: " + text
            );
        }

        const auto value =
            std::stoull(text);

        if (value < minimum ||
            value > maximum)
        {
            throw std::invalid_argument(
                "Integer outside allowed range"
            );
        }

        return static_cast<std::size_t>(value);
    }

    // --------------------------------
    // 3. 단일 공간 스냅샷 측정 결과
    // --------------------------------

    struct SnapshotRun
    {
        SpatialSearchResult brute;
        SpatialSearchResult grid;

        SpatialGridStatistics statistics;

        double bruteMs{0.0};

        double gridBuildMs{0.0};

        double gridSearchMs{0.0};

        double gridTotalMs{0.0};

        bool matches{false};
    };

    // --------------------------------
    // 4. 누적 벤치마크 통계
    // --------------------------------

    struct Totals
    {
        std::size_t snapshots{0};

        std::size_t matchedSnapshots{0};

        std::uint64_t bruteChecks{0};

        std::uint64_t gridChecks{0};

        std::uint64_t cellLookups{0};

        std::uint64_t pairHits{0};

        std::uint64_t occupiedCellsSum{0};

        std::size_t maxCellOccupancy{0};

        double bruteMs{0.0};

        double gridBuildMs{0.0};

        double gridSearchMs{0.0};

        double gridTotalMs{0.0};

        void add(const SnapshotRun& run)
        {
            ++snapshots;

            if (run.matches)
            {
                ++matchedSnapshots;
            }

            bruteChecks +=
                run.brute.distanceChecks;

            gridChecks +=
                run.grid.distanceChecks;

            cellLookups +=
                run.grid.cellLookups;

            pairHits +=
                run.grid.pairs.size();

            occupiedCellsSum +=
                run.statistics.occupiedCells;

            maxCellOccupancy =
                std::max(
                    maxCellOccupancy,
                    run.statistics.maxCellOccupancy
                );

            bruteMs += run.bruteMs;

            gridBuildMs += run.gridBuildMs;

            gridSearchMs += run.gridSearchMs;

            gridTotalMs += run.gridTotalMs;
        }

        bool passed() const
        {
            return snapshots > 0 &&
                   matchedSnapshots == snapshots &&
                   gridChecks <= bruteChecks;
        }
    };

    // --------------------------------
    // 5. 하나의 공간 스냅샷 비교
    // --------------------------------

    SnapshotRun runSnapshot(
        const std::vector<SpatialPoint>& points,
        double cellSizeKm,
        double radiusKm,
        bool gridFirst
    )
    {
        SnapshotRun run;

        const auto executeBrute =
            [&]
            {
                const auto start = Clock::now();

                run.brute =
                    SpatialGrid3D::bruteForce(
                        points,
                        radiusKm
                    );

                run.bruteMs =
                    elapsedMs(start);
            };

        const auto executeGrid =
            [&]
            {
                const auto totalStart = Clock::now();

                {
                    const auto buildStart = Clock::now();

                    const SpatialGrid3D grid(
                        points,
                        cellSizeKm
                    );

                    run.gridBuildMs =
                        elapsedMs(buildStart);

                    run.statistics =
                        grid.getStatistics();

                    const auto searchStart = Clock::now();

                    run.grid =
                        grid.findPairs(radiusKm);

                    run.gridSearchMs =
                        elapsedMs(searchStart);
                }

                // 격자 소멸 비용까지 포함
                run.gridTotalMs =
                    elapsedMs(totalStart);
            };

        // 실행 순서 교대
        if (gridFirst)
        {
            executeGrid();
            executeBrute();
        }
        else
        {
            executeBrute();
            executeGrid();
        }

        // 결과 검증은 측정 범위에서 제외
        run.matches =
            run.brute.pairs == run.grid.pairs &&
            run.grid.distanceChecks <=
                run.brute.distanceChecks;

        return run;
    }

    // --------------------------------
    // 6. 성능 측정 결과 출력
    // --------------------------------

    void printTotals(
        const Totals& totals,
        std::size_t uniquePairs
    )
    {
        std::cout
            << "\n[SPATIAL GRID STATISTICS]\n"

            << "Snapshots: "
            << totals.snapshots << "\n"

            << "Mean Occupied Cells: "
            << static_cast<double>(
                   totals.occupiedCellsSum
               ) / totals.snapshots << "\n"

            << "Max Cell Occupancy: "
            << totals.maxCellOccupancy << "\n"

            << "Cell Lookups: "
            << totals.cellLookups << "\n"

            << "Pair Hits Across Snapshots: "
            << totals.pairHits << "\n"

            << "Unique Matched Pairs: "
            << uniquePairs << "\n";

        std::cout
            << "\n[DISTANCE EVALUATIONS]\n"

            << "Brute Force Distance Checks: "
            << totals.bruteChecks << "\n"

            << "Grid Distance Checks: "
            << totals.gridChecks << "\n"

            << "Eliminated Distance Checks: "
            << totals.bruteChecks -
               totals.gridChecks << "\n";

        if (totals.bruteChecks > 0)
        {
            std::cout
                << "Distance Check Reduction: "
                << (
                    1.0 -
                    static_cast<double>(
                        totals.gridChecks
                    ) /
                    static_cast<double>(
                        totals.bruteChecks
                    )
                ) * 100.0 << " %\n";
        }

        std::cout
            << "\n[TIMING]\n"

            << "Brute Force Total: "
            << totals.bruteMs << " ms\n"

            << "Grid Build Total: "
            << totals.gridBuildMs << " ms\n"

            << "Grid Search Total: "
            << totals.gridSearchMs << " ms\n"

            << "Grid End-to-End Total: "
            << totals.gridTotalMs << " ms\n"

            << "Brute Force Mean Per Snapshot: "
            << totals.bruteMs /
               totals.snapshots << " ms\n"

            << "Grid Mean Per Snapshot: "
            << totals.gridTotalMs /
               totals.snapshots << " ms\n";

        if (totals.gridTotalMs > 0.0)
        {
            std::cout
                << "End-to-End Speedup: "
                << totals.bruteMs /
                   totals.gridTotalMs << " x\n";
        }

        std::cout
            << "\n[VALIDATION]\n"

            << "Exact Snapshot Agreement: "
            << totals.matchedSnapshots << " / "
            << totals.snapshots << "\n"

            << "Overall Validation: "
            << (totals.passed() ? "PASS" : "FAIL")
            << "\n";
    }

    // --------------------------------
    // 7. 합성 위치 데이터 생성
    // --------------------------------

    std::vector<SpatialPoint> generatePoints(
        std::size_t count,
        double halfExtentKm
    )
    {
        constexpr unsigned int seed = 42;

        std::mt19937 generator(seed);

        std::uniform_real_distribution<double>
            distribution(
                -halfExtentKm,
                halfExtentKm
            );

        std::vector<SpatialPoint> points;

        points.reserve(count);

        for (std::size_t i = 0; i < count; ++i)
        {
            const double x = distribution(generator);
            const double y = distribution(generator);
            const double z = distribution(generator);

            points.push_back({
                static_cast<int>(i + 1),
                Vector3(x, y, z)
            });
        }

        return points;
    }

    // --------------------------------
    // 8. 합성 데이터 벤치마크
    // --------------------------------

    int runSynthetic(int argc, char* argv[])
    {
        if (argc < 6 || argc > 7)
        {
            throw std::invalid_argument(
                "Usage: spatial_grid_engine synthetic "
                "<points> <half_extent_km> "
                "<radius_km> <repetitions> "
                "[cell_size_km]"
            );
        }

        const auto count =
            integer(argv[2], 2, 5000);

        const double extent =
            positive(argv[3]);

        const double radius =
            positive(argv[4]);

        const auto repetitions =
            integer(argv[5], 2, 100);

        const double cellSize =
            argc == 7
                ? positive(argv[6])
                : radius;

        if (radius > cellSize)
        {
            throw std::invalid_argument(
                "Radius exceeds cell size"
            );
        }

        if (extent > 1.0e12)
        {
            throw std::invalid_argument(
                "Synthetic extent too large"
            );
        }

        const auto points =
            generatePoints(count, extent);

        std::cout
            << "ORBIT Lab - Spatial Grid Benchmark\n"
            << "Mode: synthetic\n"

            << "Points: "
            << count << "\n"

            << "Cube Half Extent: "
            << extent << " km\n"

            << "Radius: "
            << radius << " km\n"

            << "Cell Size: "
            << cellSize << " km\n"

            << "Random Seed: 42\n"

            << "Repetitions: "
            << repetitions << "\n"

            << "Warmups: 1 per method\n";

        // Warm-up
        const auto warmup =
            runSnapshot(
                points,
                cellSize,
                radius,
                false
            );

        if (!warmup.matches)
        {
            throw std::logic_error(
                "Warm-up validation failed"
            );
        }

        Totals totals;

        std::size_t uniquePairs = 0;

        for (std::size_t r = 0;
             r < repetitions;
             ++r)
        {
            const auto run =
                runSnapshot(
                    points,
                    cellSize,
                    radius,
                    r % 2 != 0
                );

            totals.add(run);

            uniquePairs =
                run.grid.pairs.size();

            if (!run.matches)
            {
                throw std::logic_error(
                    "Synthetic search mismatch"
                );
            }
        }

        printTotals(totals, uniquePairs);

        std::cout
            << "\nNOTE: Synthetic positions are not "
            << "physical satellite orbits.\n";

        return totals.passed() ? 0 : 1;
    }

    // --------------------------------
    // 9. 실제 위성 카탈로그 벤치마크
    // --------------------------------

    int runCatalog(int argc, char* argv[])
    {
        if (argc < 7 || argc > 8)
        {
            throw std::invalid_argument(
                "Usage: spatial_grid_engine catalog "
                "<omm_csv> <start_utc> "
                "<duration_hours> <step_seconds> "
                "<radius_km> [cell_size_km]"
            );
        }

        const auto satellites =
            OMMParser::loadFromFile(argv[2]);

        if (satellites.size() < 2 ||
            satellites.size() > 100)
        {
            throw std::invalid_argument(
                "Catalog requires 2-100 satellites"
            );
        }

        const auto start =
            TimeUtils::parseISO8601(argv[3]);

        const double hours =
            positive(argv[4]);

        const double step =
            positive(argv[5]);

        const double radius =
            positive(argv[6]);

        const double cellSize =
            argc == 8
                ? positive(argv[7])
                : radius;

        if (hours > 168.0 ||
            std::floor(step) != step ||
            radius > cellSize)
        {
            throw std::invalid_argument(
                "Invalid catalog benchmark settings"
            );
        }

        const auto end =
            TimeUtils::addMinutes(
                start,
                hours * 60.0
            );

        SatelliteStateCacheConfig cacheConfig;

        cacheConfig.stepSeconds = step;

        cacheConfig.maxSatellites = 100;

        cacheConfig.maxSamples = 100000;

        const SatelliteStateCache cache(
            satellites,
            start,
            end,
            cacheConfig
        );

        const auto& cacheStats =
            cache.getStatistics();

        std::cout
            << "ORBIT Lab - Spatial Grid Benchmark\n"
            << "Mode: catalog\n"

            << "Satellites: "
            << satellites.size() << "\n"

            << "Time Samples: "
            << cache.getSampleCount() << "\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"

            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"

            << "Step: "
            << step << " sec\n"

            << "Radius: "
            << radius << " km\n"

            << "Cell Size: "
            << cellSize << " km\n"

            << "Cache Build: "
            << cacheStats.buildTimeMs << " ms\n"

            << "Cache SGP4 Calls: "
            << cacheStats.sgp4Evaluations << "\n";

        Totals totals;

        // 전체 기간 중 샘플 시각에서 한 번이라도
        // 반경 내에 존재한 고유 위성 쌍
        std::set<std::pair<int, int>> unique;

        std::vector<SpatialPoint> points;

        points.reserve(satellites.size());

        // --------------------------------
        // 10. 시각별 3D 공간 격자 구축
        // --------------------------------

        for (std::size_t t = 0;
             t < cache.getSampleCount();
             ++t)
        {
            points.clear();

            for (std::size_t i = 0;
                 i < cache.getSatelliteCount();
                 ++i)
            {
                const auto& state =
                    cache.getState(i, t);

                points.push_back({
                    state.noradId,
                    state.position
                });
            }

            // 첫 스냅샷에서 별도 Warm-up
            if (t == 0)
            {
                const auto warmup =
                    runSnapshot(
                        points,
                        cellSize,
                        radius,
                        false
                    );

                if (!warmup.matches)
                {
                    throw std::logic_error(
                        "Catalog warm-up mismatch"
                    );
                }
            }

            const auto run =
                runSnapshot(
                    points,
                    cellSize,
                    radius,
                    t % 2 != 0
                );

            if (!run.matches)
            {
                throw std::logic_error(
                    "Catalog mismatch at sample "
                    + std::to_string(t)
                );
            }

            totals.add(run);

            for (const auto& pair : run.grid.pairs)
            {
                unique.emplace(
                    pair.primaryId,
                    pair.secondaryId
                );
            }
        }

        printTotals(
            totals,
            unique.size()
        );

        std::cout
            << "\nNOTE: Cache construction and "
            << "snapshot extraction are not timed "
            << "in spatial search comparisons.\n"

            << "Results represent proximity at "
            << "sampled timestamps only.\n"

            << "This is not continuous TCA screening "
            << "or collision probability analysis.\n";

        return totals.passed() ? 0 : 1;
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        if (argc < 2)
        {
            throw std::invalid_argument(
                "Specify synthetic or catalog mode"
            );
        }

        const std::string mode = argv[1];

        if (mode == "synthetic")
        {
            return runSynthetic(argc, argv);
        }

        if (mode == "catalog")
        {
            return runCatalog(argc, argv);
        }

        throw std::invalid_argument(
            "Unknown benchmark mode"
        );
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << "\n";

        return 1;
    }
}