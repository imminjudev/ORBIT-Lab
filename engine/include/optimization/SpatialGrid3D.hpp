#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

#include "core/Vector3.hpp"

namespace orbit
{
    // 3차원 정수 셀 좌표
    struct CellCoordinate
    {
        std::int64_t x{0};
        std::int64_t y{0};
        std::int64_t z{0};

        auto operator<=>(
            const CellCoordinate&
        ) const = default;
    };

    // 공간 인덱스에 저장할 객체
    struct SpatialPoint
    {
        int id{0};

        Vector3 position;
    };

    // 근접 객체 쌍
    struct SpatialPair
    {
        int primaryId{0};
        int secondaryId{0};

        double distanceKm{0.0};

        bool operator==(
            const SpatialPair&
        ) const = default;
    };

    struct SpatialGridStatistics
    {
        std::size_t pointCount{0};

        std::size_t occupiedCells{0};

        std::size_t maxCellOccupancy{0};

        double meanCellOccupancy{0.0};

        double cellSizeKm{0.0};
    };

    struct SpatialSearchResult
    {
        std::vector<SpatialPair> pairs;

        std::uint64_t cellLookups{0};

        std::uint64_t distanceChecks{0};
    };

    class SpatialGrid3D
    {
    private:
        double cellSizeKm_;

        std::vector<SpatialPoint> points_;

        // 셀 좌표 → 객체 인덱스 배열
        using CellMap = std::map<
            CellCoordinate,
            std::vector<std::size_t>
        >;

        CellMap cells_;

        SpatialGridStatistics statistics_;

        static void validatePoints(
            const std::vector<SpatialPoint>& points
        );

        static void validateRadius(
            double radiusKm
        );

        static double distance(
            const Vector3& a,
            const Vector3& b
        );

        std::int64_t coordinate(
            double value
        ) const;

        void validateQueryRadius(
            double radiusKm
        ) const;

        std::vector<std::size_t> candidateIndices(
            const Vector3& center,
            double radiusKm,
            std::uint64_t& cellLookups
        ) const;

        static void sortPairs(
            std::vector<SpatialPair>& pairs
        );

    public:
        explicit SpatialGrid3D(
            const std::vector<SpatialPoint>& points,
            double cellSizeKm = 100.0
        );

        double getCellSizeKm() const;

        const SpatialGridStatistics&
        getStatistics() const;

        CellCoordinate getCellCoordinate(
            const Vector3& position
        ) const;

        // 반경 안에 있는 객체 ID 반환
        std::vector<int> queryRadius(
            const Vector3& center,
            double radiusKm
        ) const;

        // 공간 격자 기반 근접 쌍 탐색
        SpatialSearchResult findPairs(
            double radiusKm
        ) const;

        // 비교 기준: 모든 객체 쌍 전수 탐색
        static SpatialSearchResult bruteForce(
            const std::vector<SpatialPoint>& points,
            double radiusKm
        );
    };
}