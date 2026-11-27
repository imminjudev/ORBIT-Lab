#include "optimization/SpatialGrid3D.hpp"
#include "optimization/SpatialHash3D.hpp"
#include "optimization/SatelliteStateCache.hpp"

#include "satellite/OMMParser.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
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

    constexpr std::size_t BRUTE = 0;
    constexpr std::size_t MAP = 1;
    constexpr std::size_t HASH = 2;

    constexpr std::array<const char*, 3> MODE_NAMES{
        "BRUTE FORCE",
        "ORDERED MAP",
        "SPATIAL HASH"
    };

    // 실행 순서 편향을 줄이기 위한 순열
    constexpr std::array<
        std::array<std::size_t, 3>, 6
    > EXECUTION_ORDERS{{
        {BRUTE, MAP, HASH},
        {MAP, HASH, BRUTE},
        {HASH, BRUTE, MAP},
        {BRUTE, HASH, MAP},
        {HASH, MAP, BRUTE},
        {MAP, BRUTE, HASH}
    }};

    // ====================================
    // 1. 실행 시간 측정
    // ====================================

    double elapsedMs(Clock::time_point start)
    {
        return std::chrono::duration<
            double,
            std::milli
        >(
            Clock::now() - start
        ).count();
    }

    // ====================================
    // 2. 명령줄 인자 검증
    // ====================================

    double positive(const std::string& text)
    {
        std::size_t consumed = 0;

        const double value =
            std::stod(text, &consumed);

        if (
            consumed != text.size() ||
            !std::isfinite(value) ||
            value <= 0.0
        )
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
        if (
            text.empty() ||
            text.find_first_not_of("0123456789")
                != std::string::npos
        )
        {
            throw std::invalid_argument(
                "Invalid integer: " + text
            );
        }

        const auto value =
            std::stoull(text);

        if (
            value < minimum ||
            value > maximum
        )
        {
            throw std::invalid_argument(
                "Integer outside supported range"
            );
        }

        return static_cast<std::size_t>(value);
    }

    float parseLoadFactor(
        const std::string& text
    )
    {
        const double value = positive(text);

        if (value < 0.25 || value > 2.0)
        {
            throw std::invalid_argument(
                "Load factor must be between 0.25 and 2.0"
            );
        }

        return static_cast<float>(value);
    }

    void validateSettings(
        double radius,
        double cellSize
    )
    {
        if (radius > cellSize)
        {
            throw std::invalid_argument(
                "Radius exceeds cell size"
            );
        }

        if (
            cellSize < 1.0e-6 ||
            cellSize > 1.0e9
        )
        {
            throw std::invalid_argument(
                "Invalid cell size"
            );
        }
    }

    // ====================================
    // 3. 단일 알고리즘 실행 결과
    // ====================================

    struct AlgorithmRun
    {
        SpatialSearchResult search;

        SpatialGridStatistics grid;

        HashTableStatistics hash;

        double buildMs{0.0};

        double searchMs{0.0};

        double totalMs{0.0};
    };

    // ====================================
    // 4. 단일 스냅샷 비교 결과
    // ====================================

    struct SnapshotRun
    {
        std::array<AlgorithmRun, 3> modes;

        bool pairAgreement{false};

        bool workAgreement{false};

        bool gridAgreement{false};

        bool hashAccounting{false};

        bool agrees() const
        {
            return
                pairAgreement &&
                workAgreement &&
                gridAgreement &&
                hashAccounting;
        }
    };

    // ====================================
    // 5. 누적 알고리즘 통계
    // ====================================

    struct AlgorithmTotals
    {
        std::uint64_t distanceChecks{0};

        std::uint64_t cellLookups{0};

        std::uint64_t pairHits{0};

        double buildMs{0.0};

        double searchMs{0.0};

        double totalMs{0.0};

        void add(const AlgorithmRun& run)
        {
            distanceChecks +=
                run.search.distanceChecks;

            cellLookups +=
                run.search.cellLookups;

            pairHits +=
                run.search.pairs.size();

            buildMs += run.buildMs;

            searchMs += run.searchMs;

            totalMs += run.totalMs;
        }
    };

    // ====================================
    // 6. 누적 해시 통계
    // ====================================

    struct HashTotals
    {
        std::uint64_t occupiedCells{0};

        std::uint64_t buckets{0};

        std::uint64_t occupiedBuckets{0};

        std::uint64_t collisionBuckets{0};

        std::uint64_t excessKeys{0};

        std::size_t maxBucketSize{0};

        std::size_t changedBucketSnapshots{0};

        double loadFactorSum{0.0};

        void add(
            const HashTableStatistics& stats
        )
        {
            occupiedCells +=
                stats.occupiedCells;

            buckets +=
                stats.bucketCount;

            occupiedBuckets +=
                stats.occupiedBuckets;

            collisionBuckets +=
                stats.collisionBuckets;

            excessKeys +=
                stats.excessKeys;

            maxBucketSize =
                std::max(
                    maxBucketSize,
                    stats.maxBucketSize
                );

            loadFactorSum +=
                stats.loadFactor;

            if (
                stats.bucketCount !=
                stats.reservedBucketCount
            )
            {
                ++changedBucketSnapshots;
            }
        }

        double collisionKeyPercent() const
        {
            if (occupiedCells == 0)
            {
                return 0.0;
            }

            return
                100.0 *
                static_cast<double>(excessKeys) /
                static_cast<double>(occupiedCells);
        }
    };

    // ====================================
    // 7. 전체 벤치마크 통계
    // ====================================

    struct BenchmarkTotals
    {
        std::array<AlgorithmTotals, 3> modes;

        HashTotals hash;

        std::size_t snapshots{0};

        std::size_t matchedSnapshots{0};

        std::size_t workMatchedSnapshots{0};

        std::size_t gridMatchedSnapshots{0};

        std::size_t accountingMatchedSnapshots{0};

        std::uint64_t occupiedCellsSum{0};

        std::size_t maxCellOccupancy{0};

        void add(const SnapshotRun& run)
        {
            ++snapshots;

            if (run.pairAgreement)
            {
                ++matchedSnapshots;
            }

            if (run.workAgreement)
            {
                ++workMatchedSnapshots;
            }

            if (run.gridAgreement)
            {
                ++gridMatchedSnapshots;
            }

            if (run.hashAccounting)
            {
                ++accountingMatchedSnapshots;
            }

            for (
                std::size_t mode = 0;
                mode < modes.size();
                ++mode
            )
            {
                modes[mode].add(run.modes[mode]);
            }

            hash.add(run.modes[HASH].hash);

            occupiedCellsSum +=
                run.modes[HASH].grid.occupiedCells;

            maxCellOccupancy =
                std::max(
                    maxCellOccupancy,
                    run.modes[HASH].grid
                        .maxCellOccupancy
                );
        }

        bool passed() const
        {
            return
                snapshots > 0 &&

                matchedSnapshots == snapshots &&

                workMatchedSnapshots == snapshots &&

                gridMatchedSnapshots == snapshots &&

                accountingMatchedSnapshots == snapshots;
        }
    };

    // ====================================
    // 8. 해시 통계 일관성 검증
    // ====================================

    bool validateHashAccounting(
        const HashTableStatistics& stats
    )
    {
        return

            stats.occupiedBuckets <=
                stats.bucketCount &&

            stats.occupiedBuckets +
                stats.excessKeys ==
                stats.occupiedCells &&

            stats.collisionBuckets <=
                stats.occupiedBuckets &&

            stats.loadFactor <=
                stats.maxLoadFactor + 1.0e-6 &&

            (
                stats.occupiedCells == 0 ||
                stats.maxBucketSize >= 1
            );
    }

    // ====================================
    // 9. Brute Force 실행
    // ====================================

    AlgorithmRun executeBrute(
        const std::vector<SpatialPoint>& points,
        double radius
    )
    {
        AlgorithmRun result;

        const auto start = Clock::now();

        result.search =
            SpatialGrid3D::bruteForce(
                points,
                radius
            );

        result.totalMs =
            elapsedMs(start);

        result.searchMs =
            result.totalMs;

        return result;
    }

    // ====================================
    // 10. Ordered Map 실행
    // ====================================

    AlgorithmRun executeMap(
        const std::vector<SpatialPoint>& points,
        double cellSize,
        double radius
    )
    {
        AlgorithmRun result;

        const auto totalStart = Clock::now();

        {
            const auto buildStart = Clock::now();

            const SpatialGrid3D grid(
                points,
                cellSize
            );

            result.buildMs =
                elapsedMs(buildStart);

            result.grid =
                grid.getStatistics();

            const auto searchStart = Clock::now();

            result.search =
                grid.findPairs(radius);

            result.searchMs =
                elapsedMs(searchStart);
        }

        // 격자 소멸 비용 포함
        result.totalMs =
            elapsedMs(totalStart);

        return result;
    }

    // ====================================
    // 11. Spatial Hash 실행
    // ====================================

    AlgorithmRun executeHash(
        const std::vector<SpatialPoint>& points,
        double cellSize,
        double radius,
        float loadFactor
    )
    {
        AlgorithmRun result;

        double statisticsMs = 0.0;

        const auto totalStart = Clock::now();

        {
            const auto buildStart = Clock::now();

            const SpatialHash3D grid(
                points,
                cellSize,
                loadFactor
            );

            result.buildMs =
                elapsedMs(buildStart);

            result.grid =
                grid.getStatistics();

            const auto searchStart = Clock::now();

            result.search =
                grid.findPairs(radius);

            result.searchMs =
                elapsedMs(searchStart);

            // 버킷 통계 수집은 연구용 진단이므로
            // 핵심 탐색 성능에서 제외
            const auto statisticsStart =
                Clock::now();

            result.hash =
                grid.getHashStatistics();

            statisticsMs =
                elapsedMs(statisticsStart);
        }

        // 격자 소멸 비용은 포함하고
        // 해시 진단 통계 비용만 제외
        result.totalMs =
            std::max(
                0.0,
                elapsedMs(totalStart) - statisticsMs
            );

        return result;
    }

    // ====================================
    // 12. 세 알고리즘 결과 비교
    // ====================================

    SnapshotRun runSnapshot(
        const std::vector<SpatialPoint>& points,
        double cellSize,
        double radius,
        float loadFactor,
        std::size_t order
    )
    {
        SnapshotRun result;

        const auto& executionOrder =
            EXECUTION_ORDERS[
                order % EXECUTION_ORDERS.size()
            ];

        for (const auto mode : executionOrder)
        {
            switch (mode)
            {
                case BRUTE:

                    result.modes[BRUTE] =
                        executeBrute(
                            points,
                            radius
                        );

                    break;

                case MAP:

                    result.modes[MAP] =
                        executeMap(
                            points,
                            cellSize,
                            radius
                        );

                    break;

                case HASH:

                    result.modes[HASH] =
                        executeHash(
                            points,
                            cellSize,
                            radius,
                            loadFactor
                        );

                    break;

                default:

                    throw std::logic_error(
                        "Unknown execution mode"
                    );
            }
        }

        const auto& brute =
            result.modes[BRUTE];

        const auto& map =
            result.modes[MAP];

        const auto& hash =
            result.modes[HASH];

        // 전체 위성 쌍 및 거리의 정확한 일치
        result.pairAgreement =
            brute.search.pairs ==
                map.search.pairs &&

            map.search.pairs ==
                hash.search.pairs;

        // 자료구조 이외의 작업량이 같은지 검증
        result.workAgreement =
            map.search.cellLookups ==
                hash.search.cellLookups &&

            map.search.distanceChecks ==
                hash.search.distanceChecks &&

            hash.search.distanceChecks <=
                brute.search.distanceChecks;

        result.gridAgreement =
            map.grid.pointCount ==
                hash.grid.pointCount &&

            map.grid.occupiedCells ==
                hash.grid.occupiedCells &&

            map.grid.maxCellOccupancy ==
                hash.grid.maxCellOccupancy &&

            map.grid.meanCellOccupancy ==
                hash.grid.meanCellOccupancy &&

            map.grid.cellSizeKm ==
                hash.grid.cellSizeKm;

        result.hashAccounting =
            validateHashAccounting(hash.hash) &&

            hash.hash.occupiedCells ==
                hash.grid.occupiedCells;

        return result;
    }

    // ====================================
    // 13. 벤치마크 결과 출력
    // ====================================

    void printTotals(
        const BenchmarkTotals& totals,
        std::size_t uniquePairs
    )
    {
        const auto& brute =
            totals.modes[BRUTE];

        const auto& map =
            totals.modes[MAP];

        const auto& hash =
            totals.modes[HASH];

        const double snapshots =
            static_cast<double>(
                totals.snapshots
            );

        std::cout
            << "\n[SPATIAL GRID STATISTICS]\n"

            << "Snapshots: "
            << totals.snapshots << "\n"

            << "Mean Occupied Cells: "
            << totals.occupiedCellsSum /
                snapshots << "\n"

            << "Max Cell Occupancy: "
            << totals.maxCellOccupancy << "\n"

            << "Pair Hits Across Snapshots: "
            << hash.pairHits << "\n"

            << "Unique Matched Pairs: "
            << uniquePairs << "\n";

        // --------------------------------
        // 거리 평가량
        // --------------------------------

        std::cout
            << "\n[DISTANCE EVALUATIONS]\n"

            << "Brute Force Distance Checks: "
            << brute.distanceChecks << "\n"

            << "Map Distance Checks: "
            << map.distanceChecks << "\n"

            << "Hash Distance Checks: "
            << hash.distanceChecks << "\n"

            << "Map Cell Lookups: "
            << map.cellLookups << "\n"

            << "Hash Cell Lookups: "
            << hash.cellLookups << "\n";

        if (
            brute.distanceChecks >=
                hash.distanceChecks
        )
        {
            std::cout
                << "Eliminated Distance Checks: "
                << brute.distanceChecks -
                   hash.distanceChecks << "\n";
        }

        if (brute.distanceChecks > 0)
        {
            std::cout
                << "Distance Check Reduction: "
                << (
                    1.0 -
                    static_cast<double>(
                        hash.distanceChecks
                    ) /
                    static_cast<double>(
                        brute.distanceChecks
                    )
                ) * 100.0 << " %\n";
        }

        // --------------------------------
        // 실행 시간
        // --------------------------------

        for (
            std::size_t mode = 0;
            mode < totals.modes.size();
            ++mode
        )
        {
            const auto& value =
                totals.modes[mode];

            std::cout
                << "\n["
                << MODE_NAMES[mode]
                << " TIMING]\n"

                << "Build Total: "
                << value.buildMs << " ms\n"

                << "Search Total: "
                << value.searchMs << " ms\n"

                << "End-to-End Total: "
                << value.totalMs << " ms\n"

                << "Mean Per Snapshot: "
                << value.totalMs /
                   snapshots << " ms\n";
        }

        // --------------------------------
        // 속도 향상률
        // --------------------------------

        std::cout
            << "\n[PERFORMANCE]\n";

        if (map.totalMs > 0.0)
        {
            std::cout
                << "Brute to Map Speedup: "
                << brute.totalMs /
                   map.totalMs << " x\n";
        }

        if (hash.totalMs > 0.0)
        {
            std::cout
                << "Brute to Hash Speedup: "
                << brute.totalMs /
                   hash.totalMs << " x\n"

                << "Map to Hash Speedup: "
                << map.totalMs /
                   hash.totalMs << " x\n";
        }

        if (map.totalMs > 0.0)
        {
            std::cout
                << "Hash Time Reduction vs Map: "
                << (
                    1.0 -
                    hash.totalMs /
                    map.totalMs
                ) * 100.0 << " %\n";
        }

        // --------------------------------
        // 해시 테이블 통계
        // --------------------------------

        const auto& table =
            totals.hash;

        std::cout
            << "\n[HASH TABLE STATISTICS]\n"

            << "Mean Bucket Count: "
            << table.buckets /
               snapshots << "\n"

            << "Mean Occupied Buckets: "
            << table.occupiedBuckets /
               snapshots << "\n"

            << "Mean Collision Buckets: "
            << table.collisionBuckets /
               snapshots << "\n"

            << "Mean Excess Keys: "
            << table.excessKeys /
               snapshots << "\n"

            << "Max Bucket Size: "
            << table.maxBucketSize << "\n"

            << "Mean Load Factor: "
            << table.loadFactorSum /
               snapshots << "\n"

            << "Excess Key Percentage: "
            << table.collisionKeyPercent()
            << " %\n"

            << "Bucket Count Changed Snapshots: "
            << table.changedBucketSnapshots
            << " / "
            << totals.snapshots << "\n";

        // --------------------------------
        // 정확성 검증
        // --------------------------------

        std::cout
            << "\n[VALIDATION]\n"

            << "Exact Pair Agreement: "
            << totals.matchedSnapshots
            << " / "
            << totals.snapshots << "\n"

            << "Map Hash Work Agreement: "
            << totals.workMatchedSnapshots
            << " / "
            << totals.snapshots << "\n"

            << "Grid Statistics Agreement: "
            << totals.gridMatchedSnapshots
            << " / "
            << totals.snapshots << "\n"

            << "Hash Accounting Agreement: "
            << totals.accountingMatchedSnapshots
            << " / "
            << totals.snapshots << "\n"

            << "Overall Validation: "
            << (
                totals.passed()
                    ? "PASS"
                    : "FAIL"
            ) << "\n";
    }

    // ====================================
    // 14. 합성 데이터 생성
    // ====================================

    std::vector<SpatialPoint> generatePoints(
        std::size_t count,
        double halfExtentKm
    )
    {
        std::mt19937 generator(42);

        std::uniform_real_distribution<double>
            distribution(
                -halfExtentKm,
                halfExtentKm
            );

        std::vector<SpatialPoint> points;

        points.reserve(count);

        for (
            std::size_t i = 0;
            i < count;
            ++i
        )
        {
            const double x =
                distribution(generator);

            const double y =
                distribution(generator);

            const double z =
                distribution(generator);

            points.push_back({
                static_cast<int>(i + 1),
                Vector3(x, y, z)
            });
        }

        return points;
    }

    // ====================================
    // 15. Synthetic Benchmark
    // ====================================

    int runSynthetic(
        int argc,
        char* argv[]
    )
    {
        if (argc < 6 || argc > 8)
        {
            throw std::invalid_argument(
                "Usage: spatial_hash_engine synthetic "
                "<points> <half_extent_km> "
                "<radius_km> <repetitions> "
                "[cell_size_km] [max_load_factor]"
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
            argc >= 7
                ? positive(argv[6])
                : radius;

        const float loadFactor =
            argc >= 8
                ? parseLoadFactor(argv[7])
                : 0.75f;

        validateSettings(radius, cellSize);

        if (
            extent > 1.0e12 ||
            extent / cellSize > 1.0e9
        )
        {
            throw std::invalid_argument(
                "Synthetic extent outside supported range"
            );
        }

        const auto points =
            generatePoints(count, extent);

        std::cout
            << "====================================\n"
            << "      ORBIT Lab - Phase 4\n"
            << "      Spatial Hash Benchmark\n"
            << "====================================\n\n"

            << "Mode: synthetic\n"

            << "Points: "
            << count << "\n"

            << "Cube Half Extent: "
            << extent << " km\n"

            << "Radius: "
            << radius << " km\n"

            << "Cell Size: "
            << cellSize << " km\n"

            << "Maximum Load Factor: "
            << loadFactor << "\n"

            << "Random Seed: 42\n"

            << "Repetitions: "
            << repetitions << "\n"

            << "Warmups: 1 per method\n";

        // Warm-up은 측정 결과에서 제외
        const auto warmup =
            runSnapshot(
                points,
                cellSize,
                radius,
                loadFactor,
                0
            );

        if (!warmup.agrees())
        {
            throw std::logic_error(
                "Synthetic warm-up mismatch"
            );
        }

        BenchmarkTotals totals;

        std::size_t uniquePairs = 0;

        for (
            std::size_t r = 0;
            r < repetitions;
            ++r
        )
        {
            const auto run =
                runSnapshot(
                    points,
                    cellSize,
                    radius,
                    loadFactor,
                    r
                );

            if (!run.agrees())
            {
                throw std::logic_error(
                    "Synthetic mismatch at repetition "
                    + std::to_string(r + 1)
                );
            }

            totals.add(run);

            uniquePairs =
                run.modes[HASH]
                    .search.pairs.size();
        }

        printTotals(totals, uniquePairs);

        std::cout
            << "\nNOTE: Synthetic positions are not "
            << "physical satellite orbits.\n"

            << "Hash bucket diagnostics are excluded "
            << "from hash timing.\n";

        return totals.passed() ? 0 : 1;
    }

    // ====================================
    // 16. Catalog Benchmark
    // ====================================

    int runCatalog(
        int argc,
        char* argv[]
    )
    {
        if (argc < 7 || argc > 9)
        {
            throw std::invalid_argument(
                "Usage: spatial_hash_engine catalog "
                "<omm_csv> <start_utc> "
                "<duration_hours> <step_seconds> "
                "<radius_km> [cell_size_km] "
                "[max_load_factor]"
            );
        }

        const auto satellites =
            OMMParser::loadFromFile(argv[2]);

        if (
            satellites.size() < 2 ||
            satellites.size() > 100
        )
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
            argc >= 8
                ? positive(argv[7])
                : radius;

        const float loadFactor =
            argc >= 9
                ? parseLoadFactor(argv[8])
                : 0.75f;

        validateSettings(radius, cellSize);

        if (
            hours > 168.0 ||
            std::floor(step) != step
        )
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

        // --------------------------------
        // 기존 위성 상태 캐시 활용
        // --------------------------------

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
            << "====================================\n"
            << "      ORBIT Lab - Phase 4\n"
            << "      Spatial Hash Benchmark\n"
            << "====================================\n\n"

            << "Mode: catalog\n"

            << "Satellites: "
            << satellites.size() << "\n"

            << "Time Samples: "
            << cache.getSampleCount() << "\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start)
            << "\n"

            << "End UTC: "
            << TimeUtils::toISO8601(end)
            << "\n"

            << "Step: "
            << step << " sec\n"

            << "Radius: "
            << radius << " km\n"

            << "Cell Size: "
            << cellSize << " km\n"

            << "Maximum Load Factor: "
            << loadFactor << "\n"

            << "Cache Build: "
            << cacheStats.buildTimeMs
            << " ms\n"

            << "Cache SGP4 Calls: "
            << cacheStats.sgp4Evaluations
            << "\n";

        BenchmarkTotals totals;

        std::set<std::pair<int, int>>
            uniquePairs;

        std::vector<SpatialPoint> points;

        points.reserve(satellites.size());

        // --------------------------------
        // 17. 시간 샘플별 공간 탐색
        // --------------------------------

        for (
            std::size_t t = 0;
            t < cache.getSampleCount();
            ++t
        )
        {
            points.clear();

            for (
                std::size_t i = 0;
                i < cache.getSatelliteCount();
                ++i
            )
            {
                const auto& state =
                    cache.getState(i, t);

                points.push_back({
                    state.noradId,
                    state.position
                });
            }

            // 첫 번째 스냅샷에서 Warm-up
            if (t == 0)
            {
                const auto warmup =
                    runSnapshot(
                        points,
                        cellSize,
                        radius,
                        loadFactor,
                        0
                    );

                if (!warmup.agrees())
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
                    loadFactor,
                    t
                );

            if (!run.agrees())
            {
                throw std::logic_error(
                    "Catalog mismatch at sample "
                    + std::to_string(t)
                );
            }

            totals.add(run);

            for (
                const auto& pair :
                run.modes[HASH].search.pairs
            )
            {
                uniquePairs.emplace(
                    pair.primaryId,
                    pair.secondaryId
                );
            }
        }

        printTotals(
            totals,
            uniquePairs.size()
        );

        std::cout
            << "\nNOTE: Cache construction and "
            << "snapshot extraction are excluded "
            << "from spatial search timing.\n"

            << "Hash bucket diagnostics are excluded "
            << "from hash timing.\n"

            << "Results apply to sampled "
            << "timestamps only.\n"

            << "This is not continuous "
            << "TCA screening.\n";

        return totals.passed() ? 0 : 1;
    }
}

// ====================================
// 18. Main
// ====================================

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