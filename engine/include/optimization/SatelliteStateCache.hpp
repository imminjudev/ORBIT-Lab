#pragma once

#include <vector>
#include <unordered_map>
#include <span>
#include <optional>
#include <cstddef>

#include "core/TimeUtils.hpp"
#include "satellite/SatelliteState.hpp"
#include "satellite/OMMParser.hpp"

#include "optimization/CacheStatistics.hpp"

namespace orbit
{
    class SatelliteStateCache
    {
    private:
        SatelliteStateCacheConfig config_;

        TimeUtils::TimePoint start_{};
        TimeUtils::TimePoint end_{};

        // 공통 시간 격자
        std::vector<TimeUtils::TimePoint> timestamps_;

        // Satellite-Major 연속 메모리
        std::vector<SatelliteState> states_;

        // 위성 인덱스 -> NORAD ID
        std::vector<int> satelliteIds_;

        // NORAD ID -> 위성 인덱스
        std::unordered_map<int, std::size_t>
            satelliteIndex_;

        CacheStatistics statistics_;

        void validateConfig() const;

        void buildTimeGrid();

        std::size_t flatIndex(
            std::size_t satelliteIndex,
            std::size_t timeIndex
        ) const;

    public:
        SatelliteStateCache(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end,
            const SatelliteStateCacheConfig& config = {}
        );

        const SatelliteStateCacheConfig&
        getConfig() const;

        const CacheStatistics&
        getStatistics() const;

        const TimeUtils::TimePoint&
        getStart() const;

        const TimeUtils::TimePoint&
        getEnd() const;

        std::size_t getSatelliteCount() const;

        std::size_t getSampleCount() const;

        std::size_t getStateCount() const;

        int getNoradId(
            std::size_t satelliteIndex
        ) const;

        std::size_t getSatelliteIndex(
            int noradId
        ) const;

        const TimeUtils::TimePoint& getTimestamp(
            std::size_t timeIndex
        ) const;

        // 정확히 일치하는 시간 샘플 검색
        std::optional<std::size_t> findTimeIndex(
            const TimeUtils::TimePoint& timestamp
        ) const;

        // 인덱스 기반 상태 조회
        const SatelliteState& getState(
            std::size_t satelliteIndex,
            std::size_t timeIndex
        ) const;

        // NORAD ID 기반 상태 조회
        const SatelliteState& getStateByNoradId(
            int noradId,
            std::size_t timeIndex
        ) const;

        // 한 위성의 전체 시간별 상태를
        // 복사 없이 읽기 전용으로 접근
        std::span<const SatelliteState>
        getSatelliteStates(
            std::size_t satelliteIndex
        ) const;

        const std::vector<TimeUtils::TimePoint>&
        getTimestamps() const;
    };
}