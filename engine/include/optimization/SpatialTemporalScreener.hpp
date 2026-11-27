#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "optimization/SatelliteStateCache.hpp"

namespace orbit
{
    enum class SpatialScreeningMode
    {
        Auto,
        BruteForce,
        SpatialHash
    };

    // 입력 카탈로그 내 인덱스.
    // 항상 primaryIndex < secondaryIndex.
    struct CandidatePair
    {
        std::size_t primaryIndex{0};
        std::size_t secondaryIndex{0};

        auto operator<=>(
            const CandidatePair&
        ) const = default;
    };

    struct SpatialTemporalConfig
    {
        // 연속 시간의 속도 상한에 대한 명시적 가정.
        // 값이 없으면 어떤 쌍도 제거하지 않음.
        std::optional<double> assumedMaxSpeedKmS;

        double numericalMarginKm{1.0e-6};

        SpatialScreeningMode mode{
            SpatialScreeningMode::Auto
        };

        std::size_t hashMinSatellites{64};

        float maxLoadFactor{0.5f};
    };

    class TemporalMotionBound
    {
    public:
        static double expandedRadiusKm(
            double thresholdKm,
            double maxSpeedKmS,
            double maxStepSeconds,
            double marginKm
        );
    };

    struct SpatialTemporalStatistics
    {
        std::size_t totalPairs{0};

        std::size_t candidatePairs{0};

        std::size_t prunedPairs{0};

        std::size_t totalSnapshots{0};

        std::size_t searchedSnapshots{0};

        std::uint64_t screeningDistanceChecks{0};

        std::uint64_t screeningCellLookups{0};

        double observedMaxSpeedKmS{0.0};

        double maxStepSeconds{0.0};

        double expandedRadiusKm{0.0};

        double screeningTimeMs{0.0};

        bool usedHash{false};

        bool fallbackToAllPairs{false};

        std::string fallbackReason;

        double getPairReductionPercent() const;
    };

    struct SpatialTemporalScreeningResult
    {
        std::vector<CandidatePair> candidates;

        std::vector<CandidatePair> pruned;

        SpatialTemporalStatistics statistics;
    };

    class SpatialTemporalScreener
    {
    private:
        SpatialTemporalConfig config_;

    public:
        explicit SpatialTemporalScreener(
            const SpatialTemporalConfig& config = {}
        );

        const SpatialTemporalConfig&
        getConfig() const;

        SpatialTemporalScreeningResult screen(
            const SatelliteStateCache& cache,
            double thresholdKm
        ) const;
    };
}