#include "optimization/SpatialGrid3D.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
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

    bool agrees(
        const std::vector<SpatialPoint>& points,
        double cellSize,
        double radius
    )
    {
        const SpatialGrid3D grid(
            points,
            cellSize
        );

        const auto expected =
            SpatialGrid3D::bruteForce(
                points,
                radius
            );

        const auto actual =
            grid.findPairs(radius);

        return
            expected.pairs == actual.pairs &&
            actual.distanceChecks <=
                expected.distanceChecks;
    }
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

        const SpatialGrid3D grid(points, 100.0);

        // 1. 양수 셀 좌표
        check(
            "POSITIVE CELL COORDINATES",
            grid.getCellCoordinate(
                Vector3(125, 230, 95)
            ) == CellCoordinate{1, 2, 0}
        );

        // 2. 음수 셀 좌표
        check(
            "NEGATIVE CELL COORDINATES",
            grid.getCellCoordinate(
                Vector3(-1, -101, 50)
            ) == CellCoordinate{-1, -2, 0}
        );

        // 3. 정확한 셀 경계
        check(
            "EXACT CELL BOUNDARY",
            grid.getCellCoordinate(
                Vector3(100, -100, 0)
            ) == CellCoordinate{1, -1, 0}
        );

        // 4. 격자 구축 통계
        const auto& stats = grid.getStatistics();

        check(
            "GRID STATISTICS",
            stats.pointCount == 5 &&
            stats.occupiedCells == 4 &&
            stats.maxCellOccupancy == 2 &&
            stats.meanCellOccupancy == 1.25
        );

        // 5. 반경 탐색
        const auto nearby =
            grid.queryRadius(
                Vector3(10, 10, 10),
                40.0
            );

        check(
            "RADIUS QUERY",
            nearby == std::vector<int>{1, 2, 4}
        );

        // 6. 정확한 반경 경계 포함
        const auto boundary =
            grid.queryRadius(
                Vector3(10, 10, 10),
                100.0
            );

        check(
            "INCLUSIVE DISTANCE BOUNDARY",
            std::find(
                boundary.begin(),
                boundary.end(),
                3
            ) != boundary.end()
        );

        // 7. 기본 전수 탐색 일치
        check(
            "BRUTE FORCE AGREEMENT",
            agrees(points, 100.0, 100.0)
        );

        // 8. 인접 셀 교차
        const std::vector<SpatialPoint> adjacent{
            {1, Vector3(99, 0, 0)},
            {2, Vector3(101, 0, 0)}
        };

        check(
            "CROSS CELL PAIR",
            agrees(adjacent, 100.0, 2.0) &&
            SpatialGrid3D(adjacent, 100.0)
                .findPairs(2.0).pairs.size() == 1
        );

        // 9. 3차원 대각선 인접 셀
        const std::vector<SpatialPoint> diagonal{
            {1, Vector3(99, 99, 99)},
            {2, Vector3(101, 101, 101)}
        };

        check(
            "DIAGONAL NEIGHBOR CELL",
            agrees(diagonal, 100.0, 4.0) &&
            SpatialGrid3D(diagonal, 100.0)
                .findPairs(4.0).pairs.size() == 1
        );

        // 10. 원점 양쪽의 셀
        const std::vector<SpatialPoint> origin{
            {1, Vector3(-0.5, -0.5, -0.5)},
            {2, Vector3(0.5, 0.5, 0.5)}
        };

        check(
            "NEGATIVE POSITIVE CROSSING",
            agrees(origin, 100.0, 2.0)
        );

        // 11. 셀 경계 근처 부동소수점 값
        const std::vector<SpatialPoint> floating{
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
            agrees(floating, 100.0, 100.0)
        );

        // 12. 같은 위치 및 반경 0
        const std::vector<SpatialPoint> identical{
            {1, Vector3(50, 50, 50)},
            {2, Vector3(50, 50, 50)},
            {3, Vector3(51, 50, 50)}
        };

        check(
            "ZERO RADIUS IDENTICAL POINTS",
            agrees(identical, 100.0, 0.0) &&
            SpatialGrid3D(identical, 100.0)
                .findPairs(0.0).pairs.size() == 1
        );

        // 13. 빈 격자
        const SpatialGrid3D empty({}, 100.0);

        check(
            "EMPTY GRID",
            empty.getStatistics().occupiedCells == 0 &&
            empty.findPairs(100.0).pairs.empty() &&
            empty.queryRadius(
                Vector3(0, 0, 0),
                100.0
            ).empty()
        );

        // 14. 단일 객체
        const SpatialGrid3D single(
            {{1, Vector3(0, 0, 0)}},
            100.0
        );

        check(
            "SINGLE POINT",
            single.findPairs(100.0).pairs.empty() &&
            single.findPairs(100.0).distanceChecks == 0
        );

        // 15. 고밀도 영역에서 중복 제거
        std::vector<SpatialPoint> dense;

        for (int i = 1; i <= 100; ++i)
        {
            dense.push_back({
                i,
                Vector3(0, 0, 0)
            });
        }

        const auto denseResult =
            SpatialGrid3D(dense, 100.0)
                .findPairs(100.0);

        check(
            "DENSE CELL NO DUPLICATES",
            denseResult.pairs.size() == 4950 &&
            denseResult.distanceChecks == 4950 &&
            agrees(dense, 100.0, 100.0)
        );

        // 16. 무작위 분포 전수 탐색 검증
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
            "RANDOMIZED BRUTE FORCE AGREEMENT",
            agrees(randomPoints, 100.0, 100.0) &&
            agrees(randomPoints, 200.0, 100.0) &&
            agrees(randomPoints, 100.0, 50.0)
        );

        // 17. 입력 순서와 무관한 결과 정렬
        const auto ordered =
            SpatialGrid3D(randomPoints, 100.0)
                .findPairs(100.0);

        std::reverse(
            randomPoints.begin(),
            randomPoints.end()
        );

        const auto reversed =
            SpatialGrid3D(randomPoints, 100.0)
                .findPairs(100.0);

        check(
            "DETERMINISTIC PAIR ORDER",
            ordered.pairs == reversed.pairs
        );

        // 18. 중복 ID 거부
        check(
            "DUPLICATE ID REJECTED",
            rejects<std::invalid_argument>(
                []
                {
                    const SpatialGrid3D invalid(
                        {
                            {1, Vector3(0, 0, 0)},
                            {1, Vector3(10, 0, 0)}
                        },
                        100.0
                    );
                }
            )
        );

        // 19. 잘못된 셀 크기
        check(
            "INVALID CELL SIZE",
            rejects<std::invalid_argument>(
                [&]
                {
                    const SpatialGrid3D invalid(
                        points,
                        0.0
                    );
                }
            )
        );

        // 20. 반경 제한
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

        // 21. 비정상 위치 입력
        check(
            "NON FINITE POSITION",
            rejects<std::invalid_argument>(
                []
                {
                    const SpatialGrid3D invalid(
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
            )
        );

        // 22. 셀 정수 범위 보호
        check(
            "COORDINATE RANGE CHECK",
            rejects<std::out_of_range>(
                [&]
                {
                    grid.getCellCoordinate(
                        Vector3(1.0e15, 0, 0)
                    );
                }
            )
        );

        // 최종 출력
        const auto brute =
            SpatialGrid3D::bruteForce(
                randomPoints,
                100.0
            );

        const auto optimized =
            SpatialGrid3D(randomPoints, 100.0)
                .findPairs(100.0);

        std::cout
            << "\n[SPATIAL SEARCH STATISTICS]\n"

            << "Points: "
            << randomPoints.size() << "\n"

            << "Brute Force Distance Checks: "
            << brute.distanceChecks << "\n"

            << "Grid Distance Checks: "
            << optimized.distanceChecks << "\n"

            << "Cell Lookups: "
            << optimized.cellLookups << "\n"

            << "Matched Pairs: "
            << optimized.pairs.size() << "\n"

            << "\n====================================\n"
            << "       SPATIAL GRID 3D TEST\n"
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