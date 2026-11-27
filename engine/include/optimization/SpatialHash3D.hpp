#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "optimization/SpatialGrid3D.hpp"

namespace orbit
{
    // --------------------------------
    // 1. 사용자 정의 3차원 좌표 해시
    // --------------------------------

    struct CellCoordinateHash
    {
        std::size_t operator()(
            const CellCoordinate& cell
        ) const noexcept;
    };

    // --------------------------------
    // 2. 해시 테이블 통계
    // --------------------------------

    struct HashTableStatistics
    {
        std::size_t occupiedCells{0};

        std::size_t bucketCount{0};

        std::size_t occupiedBuckets{0};

        std::size_t collisionBuckets{0};

        std::size_t excessKeys{0};

        std::size_t maxBucketSize{0};

        std::size_t reservedBucketCount{0};

        double loadFactor{0.0};

        double maxLoadFactor{0.0};

        double getCollisionKeyPercent() const;
    };

    // --------------------------------
    // 3. 해시 기반 3D 공간 격자
    // --------------------------------

    class SpatialHash3D
    {
    private:
        double cellSizeKm_;

        std::vector<SpatialPoint> points_;

        using CellMap = std::unordered_map<
            CellCoordinate,
            std::vector<std::size_t>,
            CellCoordinateHash
        >;

        CellMap cells_;

        SpatialGridStatistics statistics_;

        std::size_t reservedBucketCount_{0};

        static void validatePoints(
            const std::vector<SpatialPoint>& points
        );

        void validateRadius(
            double radiusKm
        ) const;

        static double distance(
            const Vector3& a,
            const Vector3& b
        );

        std::int64_t coordinate(
            double value
        ) const;

        std::vector<std::size_t> candidateIndices(
            const Vector3& center,
            double radiusKm,
            std::uint64_t& cellLookups
        ) const;

    public:
        explicit SpatialHash3D(
            const std::vector<SpatialPoint>& points,
            double cellSizeKm = 100.0,
            float maxLoadFactor = 0.75f
        );

        double getCellSizeKm() const;

        CellCoordinate getCellCoordinate(
            const Vector3& position
        ) const;

        const SpatialGridStatistics&
        getStatistics() const;

        HashTableStatistics
        getHashStatistics() const;

        std::vector<int> queryRadius(
            const Vector3& center,
            double radiusKm
        ) const;

        SpatialSearchResult findPairs(
            double radiusKm
        ) const;
    };
}