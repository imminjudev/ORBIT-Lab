#include "optimization/SpatialHash3D.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <unordered_map>
#include <vector>

using namespace orbit;

namespace
{
    template<class E, class F>
    bool rejects(F&& function)
    {
        try
        {
            function();
        }
        catch (const E&)
        {
            return true;
        }

        return false;
    }

    // 세 알고리즘 비교
    bool agrees(
        const std::vector<SpatialPoint>& points,
        double cellSize,
        double radius,
        float loadFactor = 0.75f
    )
    {
        const SpatialGrid3D ordered(
            points,
            cellSize
        );

        const SpatialHash3D hashed(
            points,
            cellSize,
            loadFactor
        );

        const auto brute =
            SpatialGrid3D::bruteForce(
                points,
                radius
            );

        const auto mapResult =
            ordered.findPairs(radius);

        const auto hashResult =
            hashed.findPairs(radius);

        return

            brute.pairs == mapResult.pairs &&

            mapResult.pairs == hashResult.pairs &&

            mapResult.distanceChecks ==
                hashResult.distanceChecks &&

            mapResult.cellLookups ==
                hashResult.cellLookups &&

            ordered.getStatistics().occupiedCells ==
                hashed.getStatistics().occupiedCells &&

            ordered.getStatistics().maxCellOccupancy ==
                hashed.getStatistics().maxCellOccupancy &&

            hashResult.distanceChecks <=
                brute.distanceChecks;
    }

    // 충돌 처리를 검증하기 위한 특수 해시
    struct ConstantHash
    {
        std::size_t operator()(
            const CellCoordinate&
        ) const noexcept
        {
            return 0;
        }
    };
}

int main()
{
    std::size_t passed = 0;
    std::size_t total = 0;

    auto check =
        [&](const char* name, bool ok)
    {
        ++total;

        if (ok)
        {
            ++passed;
        }

        std::cout
            << "[" << name << "] "
            << (ok ? "PASS" : "FAIL")
            << "\n";
    };

    try
    {
        const std::vector<SpatialPoint> points{
            {1, Vector3(10, 10, 10)},
            {2, Vector3(20, 20, 20)},
            {3, Vector3(110, 10, 10)},
            {4, Vector3(-10, -10, -10)},
            {5, Vector3(1000, 1000, 1000)}
        };

        const SpatialHash3D grid(
            points,
            100.0
        );

        // 1. 동일 키의 해시값 재현성
        const CellCoordinateHash hash;

        const CellCoordinate key{-1, 2, 3};

        check(
            "HASH DETERMINISM",
            hash(key) ==
                hash(CellCoordinate{-1, 2, 3})
        );

        // 2. 강제 충돌 시에도 키가 구분되는지 검증
        std::unordered_map<
            CellCoordinate,
            int,
            ConstantHash
        > forcedCollision;

        forcedCollision[{1, 2, 3}] = 10;
        forcedCollision[{3, 2, 1}] = 20;
        forcedCollision[{-1, 2, 3}] = 30;

        check(
            "COLLISION KEY EQUALITY",
            forcedCollision.size() == 3 &&
            forcedCollision.at({1, 2, 3}) == 10 &&
            forcedCollision.at({3, 2, 1}) == 20 &&
            forcedCollision.at({-1, 2, 3}) == 30
        );

        // 3. 좌표 양자화
        check(
            "CELL COORDINATES",
            grid.getCellCoordinate(
                Vector3(125, 230, 95)
            ) == CellCoordinate{1, 2, 0} &&

            grid.getCellCoordinate(
                Vector3(-1, -101, 50)
            ) == CellCoordinate{-1, -2, 0} &&

            grid.getCellCoordinate(
                Vector3(100, -100, 0)
            ) == CellCoordinate{1, -1, 0}
        );

        // 4. 반경 검색
        check(
            "RADIUS QUERY",
            grid.queryRadius(
                Vector3(10, 10, 10),
                40.0
            ) == std::vector<int>{1, 2, 4}
        );

        // 5. 세 알고리즘 결과 비교
        check(
            "THREE WAY AGREEMENT",
            agrees(points, 100.0, 100.0)
        );

        // 6. 3차원 대각선 경계
        const std::vector<SpatialPoint> diagonal{
            {1, Vector3(99, 99, 99)},
            {2, Vector3(101, 101, 101)}
        };

        check(
            "DIAGONAL CELL BOUNDARY",
            agrees(diagonal, 100.0, 4.0) &&
            SpatialHash3D(diagonal, 100.0)
                .findPairs(4.0).pairs.size() == 1
        );

        // 7. 부동소수점 경계
        const std::vector<SpatialPoint> boundary{
            {
                1,
                Vector3(
                    std::nextafter(100.0, 0.0),
                    0, 0
                )
            },
            {2, Vector3(200, 0, 0)},
            {3, Vector3(100, 0, 0)}
        };

        check(
            "FLOATING POINT BOUNDARY",
            agrees(boundary, 100.0, 100.0)
        );

        // 8. 동일 위치 및 반경 0
        const std::vector<SpatialPoint> identical{
            {1, Vector3(0, 0, 0)},
            {2, Vector3(0, 0, 0)},
            {3, Vector3(1, 0, 0)}
        };

        check(
            "ZERO RADIUS",
            agrees(identical, 100.0, 0.0) &&
            SpatialHash3D(identical, 100.0)
                .findPairs(0.0).pairs.size() == 1
        );

        // 9. 빈 격자
        const SpatialHash3D empty(
            {},
            100.0
        );

        check(
            "EMPTY GRID",
            empty.findPairs(100.0).pairs.empty() &&
            empty.getStatistics().occupiedCells == 0 &&
            empty.getHashStatistics().excessKeys == 0 &&
            agrees({}, 100.0, 100.0)
        );

        // 10. 단일 객체
        check(
            "SINGLE POINT",
            agrees(
                {{1, Vector3(0, 0, 0)}},
                100.0,
                100.0
            )
        );

        // 11. 고밀도 분포
        std::vector<SpatialPoint> dense;

        for (int i = 1; i <= 100; ++i)
        {
            dense.push_back({
                i,
                Vector3(0, 0, 0)
            });
        }

        const SpatialHash3D denseGrid(
            dense,
            100.0
        );

        check(
            "DENSE CELL",
            agrees(dense, 100.0, 100.0) &&
            denseGrid.findPairs(100.0)
                .pairs.size() == 4950 &&
            denseGrid.getStatistics()
                .maxCellOccupancy == 100 &&
            denseGrid.getHashStatistics()
                .occupiedCells == 1 &&
            denseGrid.getHashStatistics()
                .excessKeys == 0
        );

        // 12. 무작위 입력 생성
        std::mt19937 generator(42);

        std::uniform_real_distribution<double>
            distribution(-1000.0, 1000.0);

        std::vector<SpatialPoint> randomPoints;

        for (int i = 1; i <= 1000; ++i)
        {
            const double x = distribution(generator);
            const double y = distribution(generator);
            const double z = distribution(generator);

            randomPoints.push_back({
                i,
                Vector3(x, y, z)
            });
        }

        check(
            "RANDOMIZED AGREEMENT",
            agrees(randomPoints, 100.0, 100.0) &&
            agrees(randomPoints, 200.0, 100.0) &&
            agrees(randomPoints, 500.0, 100.0)
        );

        // 13. Load Factor에 따른 결과 보존
        bool loadAgreement = true;

        for (float load :
            {0.25f, 0.5f, 0.75f, 1.0f, 2.0f})
        {
            if (!agrees(
                    randomPoints,
                    100.0,
                    100.0,
                    load
                ))
            {
                loadAgreement = false;
            }
        }

        check(
            "LOAD FACTOR AGREEMENT",
            loadAgreement
        );

        // 14. 해시 테이블 통계 검증
        const SpatialHash3D randomGrid(
            randomPoints,
            100.0,
            0.75f
        );

        const auto hashStats =
            randomGrid.getHashStatistics();

        check(
            "HASH TABLE ACCOUNTING",
            hashStats.occupiedCells ==
                randomGrid.getStatistics()
                    .occupiedCells &&

            hashStats.occupiedBuckets <=
                hashStats.bucketCount &&

            hashStats.occupiedBuckets +
                hashStats.excessKeys ==
                hashStats.occupiedCells &&

            hashStats.collisionBuckets <=
                hashStats.occupiedBuckets &&

            hashStats.loadFactor <=
                hashStats.maxLoadFactor + 1.0e-6 &&

            hashStats.maxBucketSize >= 1
        );

        // 15. 사전 할당 결과 검증
        check(
            "RESERVE ACCOUNTING",
            hashStats.reservedBucketCount ==
                hashStats.bucketCount &&

            static_cast<double>(
                hashStats.bucketCount
            ) * hashStats.maxLoadFactor
                >= randomPoints.size()
        );

        // 16. 입력 순서 변경
        const auto original =
            randomGrid.findPairs(100.0);

        std::reverse(
            randomPoints.begin(),
            randomPoints.end()
        );

        const auto reversed =
            SpatialHash3D(randomPoints, 100.0)
                .findPairs(100.0);

        check(
            "DETERMINISTIC PAIR ORDER",
            original.pairs == reversed.pairs
        );

        // 17. 중복 ID 거부
        check(
            "DUPLICATE ID REJECTED",
            rejects<std::invalid_argument>(
                []
                {
                    const SpatialHash3D invalid(
                        {
                            {1, Vector3(0, 0, 0)},
                            {1, Vector3(10, 0, 0)}
                        },
                        100.0
                    );
                }
            )
        );

        // 18. 잘못된 격자 설정 거부
        check(
            "INVALID GRID CONFIGURATION",
            rejects<std::invalid_argument>(
                [&]
                {
                    const SpatialHash3D invalid(
                        points,
                        0.0
                    );
                }
            ) &&
            rejects<std::invalid_argument>(
                [&]
                {
                    const SpatialHash3D invalid(
                        points,
                        100.0,
                        0.0f
                    );
                }
            )
        );

        // 19. 잘못된 반경 거부
        check(
            "INVALID SEARCH RADIUS",
            rejects<std::invalid_argument>(
                [&]
                {
                    grid.findPairs(-1.0);
                }
            ) &&
            rejects<std::invalid_argument>(
                [&]
                {
                    grid.findPairs(101.0);
                }
            )
        );

        // 20. 비정상 좌표 거부
        check(
            "INVALID POSITION",
            rejects<std::invalid_argument>(
                []
                {
                    const SpatialHash3D invalid(
                        {{
                            1,
                            Vector3(
                                std::numeric_limits<double>
                                    ::quiet_NaN(),
                                0,
                                0
                            )
                        }},
                        100.0
                    );
                }
            ) &&
            rejects<std::out_of_range>(
                [&]
                {
                    grid.getCellCoordinate(
                        Vector3(1.0e15, 0, 0)
                    );
                }
            )
        );

        // --------------------------------
        // 최종 결과 출력
        // --------------------------------

        std::cout
            << "\n[HASH TABLE STATISTICS]\n"

            << "Occupied Cells: "
            << hashStats.occupiedCells << "\n"

            << "Buckets: "
            << hashStats.bucketCount << "\n"

            << "Occupied Buckets: "
            << hashStats.occupiedBuckets << "\n"

            << "Collision Buckets: "
            << hashStats.collisionBuckets << "\n"

            << "Excess Keys: "
            << hashStats.excessKeys << "\n"

            << "Max Bucket Size: "
            << hashStats.maxBucketSize << "\n"

            << "Load Factor: "
            << hashStats.loadFactor << "\n"

            << "\n====================================\n"
            << "      SPATIAL HASH 3D TEST\n"
            << "====================================\n"

            << "Passed: "
            << passed << " / " << total << "\n";

        return passed == total ? 0 : 1;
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