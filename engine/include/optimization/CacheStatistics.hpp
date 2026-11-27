#pragma once

#include <cstddef>
#include <cstdint>

namespace orbit
{
    // 캐시 구축 설정
    struct SatelliteStateCacheConfig
    {
        double stepSeconds{30.0};

        std::size_t maxSatellites{1000};

        std::size_t maxSamples{1000000};

        // 상태 및 시간 배열의 논리적 메모리 제한
        // 기본값: 256 MiB
        std::size_t maxPayloadBytes{
            256ULL * 1024ULL * 1024ULL
        };
    };

    // 캐시 구축 및 메모리 통계
    struct CacheStatistics
    {
        std::size_t satelliteCount{0};
        std::size_t sampleCount{0};
        std::size_t stateCount{0};

        std::uint64_t sgp4Evaluations{0};

        std::size_t bytesPerState{0};

        // 실제 저장된 데이터 크기
        std::size_t stateBytes{0};
        std::size_t timestampBytes{0};

        // vector capacity 기준 확보된 저장 공간
        std::size_t stateCapacityBytes{0};
        std::size_t timestampCapacityBytes{0};

        double timeGridMs{0.0};
        double initializationMs{0.0};
        double propagationMs{0.0};
        double buildTimeMs{0.0};

        std::size_t getPayloadBytes() const
        {
            return stateBytes + timestampBytes;
        }

        std::size_t getReservedPayloadBytes() const
        {
            return stateCapacityBytes
                + timestampCapacityBytes;
        }

        double getPayloadMiB() const
        {
            return static_cast<double>(
                getPayloadBytes()
            ) / (1024.0 * 1024.0);
        }

        std::uint64_t getUncachedCoarseCalls() const
        {
            if (satelliteCount < 2)
            {
                return 0;
            }

            const auto n =
                static_cast<std::uint64_t>(
                    satelliteCount
                );

            const auto m =
                static_cast<std::uint64_t>(
                    sampleCount
                );

            return n * (n - 1) * m;
        }

        double getCoarseCallReductionPercent() const
        {
            const auto baseline =
                getUncachedCoarseCalls();

            if (baseline == 0)
            {
                return 0.0;
            }

            return (
                1.0 -
                static_cast<double>(sgp4Evaluations) /
                static_cast<double>(baseline)
            ) * 100.0;
        }
    };
}