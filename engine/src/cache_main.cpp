#include <iostream>
#include <iomanip>
#include <vector>
#include <string>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/AllPairsAnalyzer.hpp"

#include "optimization/SatelliteStateCache.hpp"

using namespace orbit;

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

    double positive(
        const std::string& text
    )
    {
        std::size_t consumed = 0;

        const double value =
            std::stod(text, &consumed);

        if (consumed != text.size() ||
            !std::isfinite(value) ||
            value <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid positive number: " + text
            );
        }

        return value;
    }

    // 기본 상대 운동 계산 벤치마크 결과
    struct SamplingResult
    {
        std::uint64_t pairEvaluations{0};
        std::uint64_t sgp4Evaluations{0};

        double distanceChecksum{0.0};
        double speedChecksum{0.0};

        double elapsedTimeMs{0.0};
    };

    // --------------------------------
    // SGP4 직접 계산 방식
    // --------------------------------

    SamplingResult runDirect(
        const std::vector<OMM>& satellites,
        const SatelliteStateCache& cache
    )
    {
        const auto begin = Clock::now();

        SamplingResult result;

        std::vector<SGP4Propagator> propagators;

        propagators.reserve(
            satellites.size()
        );

        for (const auto& satellite : satellites)
        {
            propagators.emplace_back();

            propagators.back().initialize(
                satellite
            );
        }

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            for (std::size_t j = i + 1;
                 j < satellites.size();
                 ++j)
            {
                for (const auto& timestamp :
                     cache.getTimestamps())
                {
                    const auto motion =
                        RelativeMotionCalculator::evaluate(
                            propagators[i],
                            propagators[j],
                            timestamp
                        );

                    result.distanceChecksum +=
                        motion.distance;

                    result.speedChecksum +=
                        motion.relativeSpeed;

                    ++result.pairEvaluations;

                    result.sgp4Evaluations += 2;
                }
            }
        }

        result.elapsedTimeMs =
            elapsedMs(begin);

        return result;
    }

    // --------------------------------
    // 위성 상태 캐싱 방식
    // --------------------------------

    SamplingResult runCached(
        const SatelliteStateCache& cache
    )
    {
        const auto begin = Clock::now();

        SamplingResult result;

        for (std::size_t i = 0;
             i < cache.getSatelliteCount();
             ++i)
        {
            // 위성 i의 전체 상태 배열을
            // 복사 없이 참조
            const auto primary =
                cache.getSatelliteStates(i);

            for (std::size_t j = i + 1;
                 j < cache.getSatelliteCount();
                 ++j)
            {
                const auto secondary =
                    cache.getSatelliteStates(j);

                for (std::size_t k = 0;
                     k < cache.getSampleCount();
                     ++k)
                {
                    const auto motion =
                        RelativeMotionCalculator::calculate(
                            primary[k],
                            secondary[k]
                        );

                    result.distanceChecksum +=
                        motion.distance;

                    result.speedChecksum +=
                        motion.relativeSpeed;

                    ++result.pairEvaluations;

                    // 캐시 조회 중 SGP4 호출 없음
                }
            }
        }

        result.elapsedTimeMs =
            elapsedMs(begin);

        return result;
    }

    // --------------------------------
    // 캐시 통계 출력
    // --------------------------------

    void printCacheStatistics(
        const SatelliteStateCache& cache
    )
    {
        const auto& stats =
            cache.getStatistics();

        std::cout
            << "\n====================================\n"
            << "          CACHE STATISTICS\n"
            << "====================================\n";

        std::cout
            << "Satellite Count: "
            << stats.satelliteCount << "\n"
            << "Time Samples: "
            << stats.sampleCount << "\n"
            << "Cached States: "
            << stats.stateCount << "\n"
            << "SGP4 Evaluations: "
            << stats.sgp4Evaluations << "\n";

        std::cout
            << "\n[MEMORY STATISTICS]\n"
            << "Bytes Per State: "
            << stats.bytesPerState << "\n"
            << "State Payload Bytes: "
            << stats.stateBytes << "\n"
            << "Timestamp Payload Bytes: "
            << stats.timestampBytes << "\n"
            << "Total Payload Bytes: "
            << stats.getPayloadBytes() << "\n"
            << "Total Payload MiB: "
            << stats.getPayloadMiB() << "\n"
            << "Reserved Payload Bytes: "
            << stats.getReservedPayloadBytes()
            << "\n";

        std::cout
            << "\n[BUILD PERFORMANCE]\n"
            << "Time Grid: "
            << stats.timeGridMs << " ms\n"
            << "SGP4 Initialization: "
            << stats.initializationMs << " ms\n"
            << "State Propagation: "
            << stats.propagationMs << " ms\n"
            << "Total Cache Build: "
            << stats.buildTimeMs << " ms\n";
    }

    // --------------------------------
    // 직접 계산 및 캐시 성능 비교
    // --------------------------------

    bool printComparison(
        const SatelliteStateCache& cache,
        const SamplingResult& direct,
        const SamplingResult& cached
    )
    {
        const auto& stats =
            cache.getStatistics();

        const double cachedTotalMs =
            stats.buildTimeMs +
            cached.elapsedTimeMs;

        const auto cachedTotalCalls =
            stats.sgp4Evaluations +
            cached.sgp4Evaluations;

        const double distanceDifference =
            std::abs(
                direct.distanceChecksum -
                cached.distanceChecksum
            );

        const double speedDifference =
            std::abs(
                direct.speedChecksum -
                cached.speedChecksum
            );

        const bool agreement =
            std::isfinite(direct.distanceChecksum) &&
            std::isfinite(cached.distanceChecksum) &&
            std::isfinite(direct.speedChecksum) &&
            std::isfinite(cached.speedChecksum) &&
            direct.pairEvaluations ==
                cached.pairEvaluations &&
            direct.sgp4Evaluations ==
                stats.getUncachedCoarseCalls() &&
            cachedTotalCalls ==
                stats.stateCount &&
            distanceDifference == 0.0 &&
            speedDifference == 0.0;

        std::cout
            << "\n====================================\n"
            << "      COARSE SAMPLING BENCHMARK\n"
            << "====================================\n";

        std::cout
            << "\n[DIRECT SGP4]\n"
            << "Pair Evaluations: "
            << direct.pairEvaluations << "\n"
            << "SGP4 Evaluations: "
            << direct.sgp4Evaluations << "\n"
            << "Initialization And Sampling Time: "
            << direct.elapsedTimeMs << " ms\n";

        std::cout
            << "\n[CACHED SAMPLING]\n"
            << "Pair Evaluations: "
            << cached.pairEvaluations << "\n"
            << "Cache Build SGP4 Evaluations: "
            << stats.sgp4Evaluations << "\n"
            << "Sampling SGP4 Evaluations: "
            << cached.sgp4Evaluations << "\n"
            << "Total SGP4 Evaluations: "
            << cachedTotalCalls << "\n"
            << "Cache Build Time: "
            << stats.buildTimeMs << " ms\n"
            << "Cached Sampling Time: "
            << cached.elapsedTimeMs << " ms\n"
            << "Total Cached Time: "
            << cachedTotalMs << " ms\n";

        std::cout
            << "\n[OPTIMIZATION RESULTS]\n";

        if (direct.sgp4Evaluations >=
            cachedTotalCalls)
        {
            std::cout
                << "Eliminated SGP4 Evaluations: "
                << direct.sgp4Evaluations -
                   cachedTotalCalls
                << "\n";
        }

        std::cout
            << "SGP4 Evaluation Reduction: "
            << stats.getCoarseCallReductionPercent()
            << " %\n";

        if (cached.elapsedTimeMs > 0.0)
        {
            std::cout
                << "Direct / Cached Sampling Ratio: "
                << direct.elapsedTimeMs /
                   cached.elapsedTimeMs
                << " x\n";
        }

        if (cachedTotalMs > 0.0)
        {
            std::cout
                << "End-to-End Sampling Speedup: "
                << direct.elapsedTimeMs /
                   cachedTotalMs
                << " x\n";
        }

        if (direct.elapsedTimeMs > 0.0)
        {
            std::cout
                << "End-to-End Time Reduction: "
                << (
                    1.0 -
                    cachedTotalMs /
                    direct.elapsedTimeMs
                   ) * 100.0
                << " %\n";
        }

        std::cout
            << "\n[RESULT VALIDATION]\n"
            << "Direct Distance Checksum: "
            << direct.distanceChecksum << "\n"
            << "Cached Distance Checksum: "
            << cached.distanceChecksum << "\n"
            << "Distance Checksum Difference: "
            << distanceDifference << "\n"
            << "Speed Checksum Difference: "
            << speedDifference << "\n"
            << "Cache Sampling Validation: "
            << (agreement ? "PASS" : "FAIL")
            << "\n";

        return agreement;
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        std::cout
            << "====================================\n"
            << "          ORBIT Lab v0.3.0\n"
            << "        Satellite State Cache\n"
            << "====================================\n\n";

        // --------------------------------
        // 1. 명령줄 인자
        // --------------------------------

        if (argc < 3 || argc > 5)
        {
            throw std::invalid_argument(
                "Usage: cache_engine "
                "<omm_csv> <start_utc> "
                "[duration_hours] [step_seconds]"
            );
        }

        const std::string inputPath =
            argv[1];

        const auto start =
            TimeUtils::parseISO8601(
                argv[2]
            );

        const double hours =
            argc >= 4
                ? positive(argv[3])
                : 24.0;

        if (hours > 168.0)
        {
            throw std::invalid_argument(
                "Duration exceeds 168 hours"
            );
        }

        SatelliteStateCacheConfig config;

        config.stepSeconds =
            argc >= 5
                ? positive(argv[4])
                : 30.0;

        const auto end =
            TimeUtils::addMinutes(
                start,
                hours * 60.0
            );

        // --------------------------------
        // 2. 위성 카탈로그 로딩
        // --------------------------------

        const auto satellites =
            OMMParser::loadFromFile(
                inputPath
            );

        if (satellites.size() < 2)
        {
            throw std::invalid_argument(
                "Benchmark requires at least "
                "two satellites"
            );
        }

        // --------------------------------
        // 3. 실험 설정 출력
        // --------------------------------

        std::cout
            << "[CONFIGURATION]\n"
            << "Input: "
            << inputPath << "\n"
            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"
            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"
            << "Satellite Count: "
            << satellites.size() << "\n"
            << "Expected Pairs: "
            << AllPairsAnalyzer::calculatePairCount(
                   satellites.size()
               )
            << "\n"
            << "Step: "
            << config.stepSeconds << " sec\n"
            << "Duration: "
            << hours << " hours\n"
            << "Memory Layout: Satellite-Major\n"
            << "Coordinate Frame: TEME\n"
            << "Execution Mode: Sequential\n";

        // --------------------------------
        // 4. 캐시 구축
        // --------------------------------

        const SatelliteStateCache cache(
            satellites,
            start,
            end,
            config
        );

        printCacheStatistics(cache);

        // --------------------------------
        // 5. 기본 직접 계산 실험
        // --------------------------------

        const auto direct =
            runDirect(
                satellites,
                cache
            );

        // --------------------------------
        // 6. 기본 캐시 조회 실험
        // --------------------------------

        const auto cached =
            runCached(cache);

        // --------------------------------
        // 7. 성능 및 결과 일치 비교
        // --------------------------------

        const bool passed =
            printComparison(
                cache,
                direct,
                cached
            );

        std::cout
            << "\nNOTE: Single-run coarse sampling benchmark.\n"
            << "TCA refinement and encounter analysis "
            << "are not included.\n"
            << "Payload memory excludes map and "
            << "allocator overhead.\n";

        return passed ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what() << "\n";

        return 1;
    }
}