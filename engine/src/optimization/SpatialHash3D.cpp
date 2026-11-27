#include "optimization/SpatialHash3D.hpp"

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
        constexpr double MAX_CELL_INDEX = 1.0e9;

        constexpr double MIN_CELL_SIZE_KM = 1.0e-6;

        constexpr double MAX_CELL_SIZE_KM = 1.0e9;

        // SplitMix64 계열의 비트 혼합 함수
        std::uint64_t mix64(
            std::uint64_t value
        ) noexcept
        {
            value += 0x9e3779b97f4a7c15ULL;

            value =
                (value ^ (value >> 30))
                * 0xbf58476d1ce4e5b9ULL;

            value =
                (value ^ (value >> 27))
                * 0x94d049bb133111ebULL;

            return value ^ (value >> 31);
        }

        bool finitePosition(
            const Vector3& position
        )
        {
            return
                std::isfinite(position.getX()) &&
                std::isfinite(position.getY()) &&
                std::isfinite(position.getZ());
        }
    }

    // --------------------------------
    // 1. 사용자 정의 좌표 해시
    // --------------------------------

    std::size_t CellCoordinateHash::operator()(
        const CellCoordinate& cell
    ) const noexcept
    {
        const auto x =
            static_cast<std::uint64_t>(cell.x);

        const auto y =
            static_cast<std::uint64_t>(cell.y);

        const auto z =
            static_cast<std::uint64_t>(cell.z);

        // 순서에 의존하는 혼합
        std::uint64_t hash = mix64(x);

        hash = mix64(hash ^ y);

        hash = mix64(hash ^ z);

        return static_cast<std::size_t>(hash);
    }

    // --------------------------------
    // 2. 버킷 내 초과 키 비율
    // --------------------------------

    double
    HashTableStatistics::getCollisionKeyPercent() const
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

    // --------------------------------
    // 3. 입력 데이터 검증
    // --------------------------------

    void SpatialHash3D::validatePoints(
        const std::vector<SpatialPoint>& points
    )
    {
        // Map 버전과 동일한 ID 검증 방식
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
    // 4. 반경 검증
    // --------------------------------

    void SpatialHash3D::validateRadius(
        double radiusKm
    ) const
    {
        if (!std::isfinite(radiusKm) ||
            radiusKm < 0.0 ||
            radiusKm > cellSizeKm_)
        {
            throw std::invalid_argument(
                "Invalid spatial search radius"
            );
        }
    }

    // --------------------------------
    // 5. 유클리드 거리 계산
    // --------------------------------

    double SpatialHash3D::distance(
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
    // 6. 좌표 양자화
    // --------------------------------

    std::int64_t SpatialHash3D::coordinate(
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

    CellCoordinate
    SpatialHash3D::getCellCoordinate(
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
    // 7. 생성자 및 해시 격자 구축
    // --------------------------------

    SpatialHash3D::SpatialHash3D(
        const std::vector<SpatialPoint>& points,
        double cellSizeKm,
        float maxLoadFactor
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

        if (!std::isfinite(maxLoadFactor) ||
            maxLoadFactor < 0.25f ||
            maxLoadFactor > 2.0f)
        {
            throw std::invalid_argument(
                "Invalid maximum load factor"
            );
        }

        validatePoints(points_);

        // 적재율 설정 후 버킷 사전 확보
        cells_.max_load_factor(maxLoadFactor);

        cells_.reserve(points_.size());

        reservedBucketCount_ =
            cells_.bucket_count();

        // 객체를 해시 격자에 삽입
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

    // --------------------------------
    // 8. 기본 격자 통계
    // --------------------------------

    double SpatialHash3D::getCellSizeKm() const
    {
        return cellSizeKm_;
    }

    const SpatialGridStatistics&
    SpatialHash3D::getStatistics() const
    {
        return statistics_;
    }

    // --------------------------------
    // 9. 해시 테이블 통계
    // --------------------------------

    HashTableStatistics
    SpatialHash3D::getHashStatistics() const
    {
        HashTableStatistics result;

        result.occupiedCells =
            cells_.size();

        result.bucketCount =
            cells_.bucket_count();

        result.reservedBucketCount =
            reservedBucketCount_;

        result.loadFactor =
            cells_.load_factor();

        result.maxLoadFactor =
            cells_.max_load_factor();

        for (std::size_t i = 0;
             i < result.bucketCount;
             ++i)
        {
            const auto size =
                cells_.bucket_size(i);

            if (size == 0)
            {
                continue;
            }

            ++result.occupiedBuckets;

            if (size > 1)
            {
                ++result.collisionBuckets;

                result.excessKeys +=
                    size - 1;
            }

            result.maxBucketSize =
                std::max(
                    result.maxBucketSize,
                    size
                );
        }

        return result;
    }

    // --------------------------------
    // 10. 인접 셀 후보 조회
    // --------------------------------

    std::vector<std::size_t>
    SpatialHash3D::candidateIndices(
        const Vector3& center,
        double radiusKm,
        std::uint64_t& cellLookups
    ) const
    {
        validateRadius(radiusKm);

        getCellCoordinate(center);

        const double infinity =
            std::numeric_limits<double>::infinity();

        // Step 27의 경계 처리 방식 유지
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

                    // 평균 O(1) 해시 조회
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
    // 11. 반경 기반 객체 검색
    // --------------------------------

    std::vector<int> SpatialHash3D::queryRadius(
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
    // 12. 중복 없는 근접 쌍 탐색
    // --------------------------------

    SpatialSearchResult SpatialHash3D::findPairs(
        double radiusKm
    ) const
    {
        validateRadius(radiusKm);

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

        // 해시 테이블의 순서와 관계없이
        // 기존 Map 버전과 동일한 결과 순서 유지
        std::sort(
            result.pairs.begin(),
            result.pairs.end(),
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

        return result;
    }
}