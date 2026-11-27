#include "optimization/SpatialGrid3D.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <tuple>

namespace orbit
{
    namespace
    {
        // 수치 안정성과 정수 변환 범위 제한
        constexpr double MAX_CELL_INDEX = 1.0e9;

        constexpr double MIN_CELL_SIZE_KM = 1.0e-6;

        constexpr double MAX_CELL_SIZE_KM = 1.0e9;

        bool finitePosition(const Vector3& p)
        {
            return
                std::isfinite(p.getX()) &&
                std::isfinite(p.getY()) &&
                std::isfinite(p.getZ());
        }
    }

    // --------------------------------
    // 1. 입력 객체 검증
    // --------------------------------

    void SpatialGrid3D::validatePoints(
        const std::vector<SpatialPoint>& points
    )
    {
        std::set<int> ids;

        for (const auto& point : points)
        {
            if (point.id <= 0)
            {
                throw std::invalid_argument(
                    "Invalid spatial point ID"
                );
            }

            if (!finitePosition(point.position))
            {
                throw std::invalid_argument(
                    "Non-finite spatial position"
                );
            }

            if (!ids.insert(point.id).second)
            {
                throw std::invalid_argument(
                    "Duplicate spatial point ID"
                );
            }
        }
    }

    // --------------------------------
    // 2. 탐색 반경 검증
    // --------------------------------

    void SpatialGrid3D::validateRadius(
        double radiusKm
    )
    {
        if (!std::isfinite(radiusKm) ||
            radiusKm < 0.0)
        {
            throw std::invalid_argument(
                "Invalid search radius"
            );
        }
    }

    void SpatialGrid3D::validateQueryRadius(
        double radiusKm
    ) const
    {
        validateRadius(radiusKm);

        // 이번 단계에서는 국소 인접 셀 탐색만 지원
        if (radiusKm > cellSizeKm_)
        {
            throw std::invalid_argument(
                "Search radius exceeds cell size"
            );
        }
    }

    // --------------------------------
    // 3. 유클리드 거리
    // --------------------------------

    double SpatialGrid3D::distance(
        const Vector3& a,
        const Vector3& b
    )
    {
        return std::hypot(
            a.getX() - b.getX(),
            a.getY() - b.getY(),
            a.getZ() - b.getZ()
        );
    }

    // --------------------------------
    // 4. 실수 좌표를 정수 셀로 변환
    // --------------------------------

    std::int64_t SpatialGrid3D::coordinate(
        double value
    ) const
    {
        const double scaled =
            value / cellSizeKm_;

        if (!std::isfinite(scaled) ||
            std::abs(scaled) > MAX_CELL_INDEX)
        {
            throw std::out_of_range(
                "Spatial coordinate outside supported range"
            );
        }

        return static_cast<std::int64_t>(
            std::floor(scaled)
        );
    }

    CellCoordinate SpatialGrid3D::getCellCoordinate(
        const Vector3& position
    ) const
    {
        return {
            coordinate(position.getX()),
            coordinate(position.getY()),
            coordinate(position.getZ())
        };
    }

    // --------------------------------
    // 5. 생성자 및 격자 구축
    // --------------------------------

    SpatialGrid3D::SpatialGrid3D(
        const std::vector<SpatialPoint>& points,
        double cellSizeKm
    )
        : cellSizeKm_(cellSizeKm),
          points_(points)
    {
        if (!std::isfinite(cellSizeKm_) ||
            cellSizeKm_ < MIN_CELL_SIZE_KM ||
            cellSizeKm_ > MAX_CELL_SIZE_KM)
        {
            throw std::invalid_argument(
                "Invalid grid cell size"
            );
        }

        validatePoints(points_);

        for (std::size_t i = 0;
             i < points_.size();
             ++i)
        {
            const auto cell =
                getCellCoordinate(
                    points_[i].position
                );

            auto& bucket = cells_[cell];

            bucket.push_back(i);

            statistics_.maxCellOccupancy =
                std::max(
                    statistics_.maxCellOccupancy,
                    bucket.size()
                );
        }

        statistics_.pointCount =
            points_.size();

        statistics_.occupiedCells =
            cells_.size();

        statistics_.cellSizeKm =
            cellSizeKm_;

        if (!cells_.empty())
        {
            statistics_.meanCellOccupancy =
                static_cast<double>(
                    points_.size()
                ) /
                static_cast<double>(
                    cells_.size()
                );
        }
    }

    double SpatialGrid3D::getCellSizeKm() const
    {
        return cellSizeKm_;
    }

    const SpatialGridStatistics&
    SpatialGrid3D::getStatistics() const
    {
        return statistics_;
    }

    // --------------------------------
    // 6. 반경과 교차할 수 있는 셀 검색
    // --------------------------------

    std::vector<std::size_t>
    SpatialGrid3D::candidateIndices(
        const Vector3& center,
        double radiusKm,
        std::uint64_t& cellLookups
    ) const
    {
        validateQueryRadius(radiusKm);

        // 중심 좌표의 유효 범위 확인
        getCellCoordinate(center);

        const double infinity =
            std::numeric_limits<double>::infinity();

        // 부동소수점 반올림으로 경계 셀을
        // 누락할 가능성을 줄이기 위해
        // 탐색 범위를 바깥쪽으로 확장
        const auto lower =
            [&](double value)
            {
                const double edge =
                    std::nextafter(
                        value - radiusKm,
                        -infinity
                    );

                const double scaled =
                    std::nextafter(
                        edge / cellSizeKm_,
                        -infinity
                    );

                return static_cast<std::int64_t>(
                    std::floor(scaled)
                );
            };

        const auto upper =
            [&](double value)
            {
                const double edge =
                    std::nextafter(
                        value + radiusKm,
                        infinity
                    );

                const double scaled =
                    std::nextafter(
                        edge / cellSizeKm_,
                        infinity
                    );

                return static_cast<std::int64_t>(
                    std::floor(scaled)
                );
            };

        const CellCoordinate minCell{
            lower(center.getX()),
            lower(center.getY()),
            lower(center.getZ())
        };

        const CellCoordinate maxCell{
            upper(center.getX()),
            upper(center.getY()),
            upper(center.getZ())
        };

        std::vector<std::size_t> result;

        for (auto x = minCell.x;
             x <= maxCell.x;
             ++x)
        {
            for (auto y = minCell.y;
                 y <= maxCell.y;
                 ++y)
            {
                for (auto z = minCell.z;
                     z <= maxCell.z;
                     ++z)
                {
                    ++cellLookups;

                    const auto found =
                        cells_.find({x, y, z});

                    if (found == cells_.end())
                    {
                        continue;
                    }

                    result.insert(
                        result.end(),
                        found->second.begin(),
                        found->second.end()
                    );
                }
            }
        }

        return result;
    }

    // --------------------------------
    // 7. 반경 내 객체 탐색
    // --------------------------------

    std::vector<int> SpatialGrid3D::queryRadius(
        const Vector3& center,
        double radiusKm
    ) const
    {
        std::uint64_t ignoredLookups = 0;

        const auto candidates =
            candidateIndices(
                center,
                radiusKm,
                ignoredLookups
            );

        std::vector<int> result;

        for (const auto index : candidates)
        {
            const auto& point =
                points_[index];

            if (distance(
                    center,
                    point.position
                ) <= radiusKm)
            {
                result.push_back(point.id);
            }
        }

        std::sort(
            result.begin(),
            result.end()
        );

        return result;
    }

    // --------------------------------
    // 8. 결과 정렬
    // --------------------------------

    void SpatialGrid3D::sortPairs(
        std::vector<SpatialPair>& pairs
    )
    {
        std::sort(
            pairs.begin(),
            pairs.end(),
            [](const SpatialPair& a,
               const SpatialPair& b)
            {
                return
                    std::tie(
                        a.primaryId,
                        a.secondaryId
                    ) <
                    std::tie(
                        b.primaryId,
                        b.secondaryId
                    );
            }
        );
    }

    // --------------------------------
    // 9. 공간 격자 기반 근접 쌍 탐색
    // --------------------------------

    SpatialSearchResult SpatialGrid3D::findPairs(
        double radiusKm
    ) const
    {
        validateQueryRadius(radiusKm);

        SpatialSearchResult result;

        for (std::size_t i = 0;
             i < points_.size();
             ++i)
        {
            const auto candidates =
                candidateIndices(
                    points_[i].position,
                    radiusKm,
                    result.cellLookups
                );

            for (const auto j : candidates)
            {
                // 자기 자신 및 중복 비교 제거
                if (j <= i)
                {
                    continue;
                }

                ++result.distanceChecks;

                const double d =
                    distance(
                        points_[i].position,
                        points_[j].position
                    );

                if (d <= radiusKm)
                {
                    result.pairs.push_back({
                        std::min(
                            points_[i].id,
                            points_[j].id
                        ),

                        std::max(
                            points_[i].id,
                            points_[j].id
                        ),

                        d
                    });
                }
            }
        }

        sortPairs(result.pairs);

        return result;
    }

    // --------------------------------
    // 10. 기준 알고리즘: Brute Force
    // --------------------------------

    SpatialSearchResult SpatialGrid3D::bruteForce(
        const std::vector<SpatialPoint>& points,
        double radiusKm
    )
    {
        validateRadius(radiusKm);

        validatePoints(points);

        SpatialSearchResult result;

        for (std::size_t i = 0;
             i < points.size();
             ++i)
        {
            for (std::size_t j = i + 1;
                 j < points.size();
                 ++j)
            {
                ++result.distanceChecks;

                const double d =
                    distance(
                        points[i].position,
                        points[j].position
                    );

                if (d <= radiusKm)
                {
                    result.pairs.push_back({
                        std::min(
                            points[i].id,
                            points[j].id
                        ),

                        std::max(
                            points[i].id,
                            points[j].id
                        ),

                        d
                    });
                }
            }
        }

        sortPairs(result.pairs);

        return result;
    }
}