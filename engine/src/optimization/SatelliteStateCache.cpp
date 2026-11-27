#include "optimization/SatelliteStateCache.hpp"

#include "propagation/SGP4Propagator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        double elapsedMs(
            const Clock::time_point& start
        )
        {
            return std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();
        }

        // size_t 곱셈 오버플로 방지
        std::size_t checkedMultiply(
            std::size_t a,
            std::size_t b
        )
        {
            if (b != 0 &&
                a > std::numeric_limits<std::size_t>::max() / b)
            {
                throw std::overflow_error(
                    "Cache size multiplication overflow"
                );
            }

            return a * b;
        }

        // size_t 덧셈 오버플로 방지
        std::size_t checkedAdd(
            std::size_t a,
            std::size_t b
        )
        {
            if (a >
                std::numeric_limits<std::size_t>::max() - b)
            {
                throw std::overflow_error(
                    "Cache size addition overflow"
                );
            }

            return a + b;
        }
    }

    // --------------------------------
    // 1. 캐시 생성자
    // --------------------------------

    SatelliteStateCache::SatelliteStateCache(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const SatelliteStateCacheConfig& config
    )
        : config_(config),
          start_(start),
          end_(end)
    {
        const auto totalStart = Clock::now();

        validateConfig();

        if (start_ >= end_)
        {
            throw std::invalid_argument(
                "Invalid cache time interval"
            );
        }

        if (satellites.empty())
        {
            throw std::invalid_argument(
                "Empty satellite catalog"
            );
        }

        if (satellites.size() > config_.maxSatellites)
        {
            throw std::invalid_argument(
                "Maximum cache satellite count exceeded"
            );
        }

        statistics_.satelliteCount =
            satellites.size();

        statistics_.bytesPerState =
            sizeof(SatelliteState);

        // --------------------------------
        // 2. NORAD ID 인덱스 생성
        // --------------------------------

        satelliteIds_.reserve(
            satellites.size()
        );

        satelliteIndex_.reserve(
            satellites.size()
        );

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            const int id =
                satellites[i].noradId;

            if (id <= 0)
            {
                throw std::invalid_argument(
                    "Invalid satellite NORAD ID"
                );
            }

            if (!satelliteIndex_.emplace(
                    id, i
                ).second)
            {
                throw std::invalid_argument(
                    "Duplicate NORAD ID: " +
                    std::to_string(id)
                );
            }

            satelliteIds_.push_back(id);
        }

        // --------------------------------
        // 3. 공통 시간 격자 구축
        // --------------------------------

        const auto gridStart = Clock::now();

        buildTimeGrid();

        statistics_.timeGridMs =
            elapsedMs(gridStart);

        statistics_.sampleCount =
            timestamps_.size();

        statistics_.stateCount =
            checkedMultiply(
                satellites.size(),
                timestamps_.size()
            );

        statistics_.stateBytes =
            checkedMultiply(
                statistics_.stateCount,
                sizeof(SatelliteState)
            );

        statistics_.timestampBytes =
            checkedMultiply(
                timestamps_.size(),
                sizeof(TimeUtils::TimePoint)
            );

        const auto requiredBytes =
            checkedAdd(
                statistics_.stateBytes,
                statistics_.timestampBytes
            );

        // 상태 배열 할당 전에 메모리 제한 확인
        if (requiredBytes > config_.maxPayloadBytes)
        {
            throw std::length_error(
                "Cache payload memory limit exceeded"
            );
        }

        if (statistics_.stateCount >
            states_.max_size())
        {
            throw std::length_error(
                "Cache vector maximum size exceeded"
            );
        }

        // --------------------------------
        // 4. SGP4 초기화
        // --------------------------------

        const auto initializationStart =
            Clock::now();

        std::vector<SGP4Propagator> propagators;

        propagators.reserve(
            satellites.size()
        );

        for (const auto& satellite : satellites)
        {
            propagators.emplace_back();

            try
            {
                propagators.back().initialize(
                    satellite
                );
            }
            catch (const std::exception& error)
            {
                throw std::runtime_error(
                    "SGP4 cache initialization failed for " +
                    std::to_string(satellite.noradId) +
                    ": " + error.what()
                );
            }
        }

        statistics_.initializationMs =
            elapsedMs(initializationStart);

        // --------------------------------
        // 5. 연속 메모리 확보
        // --------------------------------

        states_.reserve(
            statistics_.stateCount
        );

        // --------------------------------
        // 6. 위성 상태 사전 계산
        // --------------------------------

        const auto propagationStart =
            Clock::now();

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            const auto& propagator =
                propagators[i];

            for (const auto& timestamp : timestamps_)
            {
                try
                {
                    const auto state =
                        propagator.propagate(
                            timestamp
                        );

                    if (state.noradId !=
                        satelliteIds_[i])
                    {
                        throw std::runtime_error(
                            "Cache state NORAD ID mismatch"
                        );
                    }

                    if (state.timestamp != timestamp)
                    {
                        throw std::runtime_error(
                            "Cache state timestamp mismatch"
                        );
                    }

                    states_.push_back(state);

                    ++statistics_.sgp4Evaluations;
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error(
                        "Cache propagation failed for " +
                        std::to_string(satelliteIds_[i]) +
                        " at " +
                        TimeUtils::toISO8601(timestamp) +
                        ": " + error.what()
                    );
                }
            }
        }

        statistics_.propagationMs =
            elapsedMs(propagationStart);

        // --------------------------------
        // 7. 메모리 통계 계산
        // --------------------------------

        statistics_.stateCapacityBytes =
            checkedMultiply(
                states_.capacity(),
                sizeof(SatelliteState)
            );

        statistics_.timestampCapacityBytes =
            checkedMultiply(
                timestamps_.capacity(),
                sizeof(TimeUtils::TimePoint)
            );

        // --------------------------------
        // 8. 캐시 일관성 검증
        // --------------------------------

        if (states_.size() !=
                statistics_.stateCount ||
            statistics_.sgp4Evaluations !=
                statistics_.stateCount ||
            timestamps_.front() != start_ ||
            timestamps_.back() != end_)
        {
            throw std::logic_error(
                "Satellite state cache validation failed"
            );
        }

        statistics_.buildTimeMs =
            elapsedMs(totalStart);
    }

    // --------------------------------
    // 9. 캐시 설정 검증
    // --------------------------------

    void SatelliteStateCache::validateConfig() const
    {
        if (!std::isfinite(config_.stepSeconds) ||
            config_.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid cache time step"
            );
        }

        if (config_.maxSatellites == 0 ||
            config_.maxSamples < 2 ||
            config_.maxPayloadBytes == 0)
        {
            throw std::invalid_argument(
                "Invalid cache size limits"
            );
        }
    }

    // --------------------------------
    // 10. 공통 시간 격자 구축
    // --------------------------------

    void SatelliteStateCache::buildTimeGrid()
    {
        timestamps_.clear();

        // 시간 샘플 하나당 필요한 논리적 저장 공간
        const auto bytesPerSample =
            checkedAdd(
                checkedMultiply(
                    satelliteIds_.size(),
                    sizeof(SatelliteState)
                ),
                sizeof(TimeUtils::TimePoint)
            );

        const auto memoryLimitedSamples =
            config_.maxPayloadBytes /
            bytesPerSample;

        const auto sampleLimit =
            std::min(
                config_.maxSamples,
                memoryLimitedSamples
            );

        if (sampleLimit < 2)
        {
            throw std::length_error(
                "Insufficient cache memory for time grid"
            );
        }

        auto current = start_;

        timestamps_.push_back(current);

        while (current < end_)
        {
            if (timestamps_.size() >= sampleLimit)
            {
                throw std::length_error(
                    "Cache sample or payload limit exceeded"
                );
            }

            const double remainingSeconds =
                std::chrono::duration<double>(
                    end_ - current
                ).count();

            TimeUtils::TimePoint next;

            // 마지막 구간이 step보다 짧더라도
            // 정확한 종료 시각을 포함
            if (remainingSeconds <= config_.stepSeconds)
            {
                next = end_;
            }
            else
            {
                next = TimeUtils::addMinutes(
                    current,
                    config_.stepSeconds / 60.0
                );

                if (next > end_)
                {
                    next = end_;
                }
            }

            // 시간 해상도보다 작은 step 등 방지
            if (next <= current)
            {
                throw std::runtime_error(
                    "Cache time grid made no forward progress"
                );
            }

            timestamps_.push_back(next);

            current = next;
        }
    }

    // --------------------------------
    // 11. 2차원 인덱스 -> 1차원 인덱스
    // --------------------------------

    std::size_t SatelliteStateCache::flatIndex(
        std::size_t satelliteIndex,
        std::size_t timeIndex
    ) const
    {
        if (satelliteIndex >= satelliteIds_.size())
        {
            throw std::out_of_range(
                "Cache satellite index out of range"
            );
        }

        if (timeIndex >= timestamps_.size())
        {
            throw std::out_of_range(
                "Cache time index out of range"
            );
        }

        return satelliteIndex *
               timestamps_.size() +
               timeIndex;
    }

    // --------------------------------
    // 12. 기본 조회 함수
    // --------------------------------

    const SatelliteStateCacheConfig&
    SatelliteStateCache::getConfig() const
    {
        return config_;
    }

    const CacheStatistics&
    SatelliteStateCache::getStatistics() const
    {
        return statistics_;
    }

    const TimeUtils::TimePoint&
    SatelliteStateCache::getStart() const
    {
        return start_;
    }

    const TimeUtils::TimePoint&
    SatelliteStateCache::getEnd() const
    {
        return end_;
    }

    std::size_t
    SatelliteStateCache::getSatelliteCount() const
    {
        return satelliteIds_.size();
    }

    std::size_t
    SatelliteStateCache::getSampleCount() const
    {
        return timestamps_.size();
    }

    std::size_t
    SatelliteStateCache::getStateCount() const
    {
        return states_.size();
    }

    // --------------------------------
    // 13. 위성 인덱스 조회
    // --------------------------------

    int SatelliteStateCache::getNoradId(
        std::size_t satelliteIndex
    ) const
    {
        return satelliteIds_.at(
            satelliteIndex
        );
    }

    std::size_t SatelliteStateCache::getSatelliteIndex(
        int noradId
    ) const
    {
        const auto it =
            satelliteIndex_.find(noradId);

        if (it == satelliteIndex_.end())
        {
            throw std::out_of_range(
                "NORAD ID not found in cache: " +
                std::to_string(noradId)
            );
        }

        return it->second;
    }

    // --------------------------------
    // 14. 시간 인덱스 조회
    // --------------------------------

    const TimeUtils::TimePoint&
    SatelliteStateCache::getTimestamp(
        std::size_t timeIndex
    ) const
    {
        return timestamps_.at(timeIndex);
    }

    std::optional<std::size_t>
    SatelliteStateCache::findTimeIndex(
        const TimeUtils::TimePoint& timestamp
    ) const
    {
        // 정렬된 시간 배열에서 이분 탐색
        const auto it =
            std::lower_bound(
                timestamps_.begin(),
                timestamps_.end(),
                timestamp
            );

        if (it == timestamps_.end() ||
            *it != timestamp)
        {
            return std::nullopt;
        }

        return static_cast<std::size_t>(
            it - timestamps_.begin()
        );
    }

    // --------------------------------
    // 15. 위성 상태 조회
    // --------------------------------

    const SatelliteState&
    SatelliteStateCache::getState(
        std::size_t satelliteIndex,
        std::size_t timeIndex
    ) const
    {
        return states_[
            flatIndex(
                satelliteIndex,
                timeIndex
            )
        ];
    }

    const SatelliteState&
    SatelliteStateCache::getStateByNoradId(
        int noradId,
        std::size_t timeIndex
    ) const
    {
        return getState(
            getSatelliteIndex(noradId),
            timeIndex
        );
    }

    // --------------------------------
    // 16. 위성별 연속 메모리 조회
    // --------------------------------

    std::span<const SatelliteState>
    SatelliteStateCache::getSatelliteStates(
        std::size_t satelliteIndex
    ) const
    {
        const auto offset =
            flatIndex(
                satelliteIndex,
                0
            );

        return std::span<const SatelliteState>(
            states_.data() + offset,
            timestamps_.size()
        );
    }

    const std::vector<TimeUtils::TimePoint>&
    SatelliteStateCache::getTimestamps() const
    {
        return timestamps_;
    }
}