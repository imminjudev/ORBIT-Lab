#include <iostream>
#include <vector>
#include <string>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <exception>

#include "optimization/SatelliteStateCache.hpp"

#include "propagation/SGP4Propagator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/RelativeMotionCalculator.hpp"

using namespace orbit;

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    auto check =
        [&](const std::string& name, bool success)
    {
        ++total;

        if (success)
        {
            ++passed;
        }

        std::cout
            << "[" << name << "] "
            << (success ? "PASS" : "FAIL")
            << "\n";
    };

    try
    {
        // --------------------------------
        // 1. 테스트 데이터 준비
        // --------------------------------

        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        auto first = records.at(0);
        auto second = first;
        auto third = first;

        second.noradId = first.noradId + 1;
        second.name = "SYNTHETIC OFFSET A";

        second.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 1.0,
                360.0
            );

        third.noradId = first.noradId + 2;
        third.name = "SYNTHETIC OFFSET B";

        third.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 2.0,
                360.0
            );

        const std::vector<OMM> satellites{
            first,
            second,
            third
        };

        const auto start =
            TimeUtils::parseISO8601(
                "2026-11-26T04:00:00Z"
            );

        const auto end =
            start + std::chrono::seconds(600);

        SatelliteStateCacheConfig config;

        config.stepSeconds = 30.0;

        const SatelliteStateCache cache(
            satellites,
            start,
            end,
            config
        );

        const auto& stats =
            cache.getStatistics();

        // --------------------------------
        // 2. 전체 상태 개수
        // --------------------------------

        // 600 / 30 + 1 = 21 samples
        // 3 satellites * 21 = 63 states

        check(
            "CACHE DIMENSIONS",
            cache.getSatelliteCount() == 3 &&
            cache.getSampleCount() == 21 &&
            cache.getStateCount() == 63
        );

        // --------------------------------
        // 3. 시간 격자
        // --------------------------------

        bool validGrid =
            cache.getTimestamp(0) == start &&
            cache.getTimestamp(20) == end;

        for (std::size_t j = 0;
             j < cache.getSampleCount();
             ++j)
        {
            const auto expected =
                start + std::chrono::seconds(
                    static_cast<long long>(j) * 30
                );

            if (cache.getTimestamp(j) != expected)
            {
                validGrid = false;
            }
        }

        check(
            "TIME GRID",
            validGrid
        );

        // --------------------------------
        // 4. 종료 시각 정확한 포함
        // --------------------------------

        const auto shortEnd =
            start + std::chrono::seconds(65);

        const SatelliteStateCache partial(
            {first},
            start,
            shortEnd,
            config
        );

        check(
            "PARTIAL FINAL TIME STEP",
            partial.getSampleCount() == 4 &&
            partial.getTimestamp(2) ==
                start + std::chrono::seconds(60) &&
            partial.getTimestamp(3) == shortEnd
        );

        // --------------------------------
        // 5. NORAD ID 인덱싱
        // --------------------------------

        check(
            "NORAD ID INDEXING",
            cache.getSatelliteIndex(first.noradId) == 0 &&
            cache.getSatelliteIndex(second.noradId) == 1 &&
            cache.getSatelliteIndex(third.noradId) == 2 &&
            cache.getNoradId(1) == second.noradId
        );

        // --------------------------------
        // 6. 시간 인덱싱
        // --------------------------------

        const auto exact =
            cache.findTimeIndex(
                start + std::chrono::seconds(90)
            );

        const auto missing =
            cache.findTimeIndex(
                start + std::chrono::seconds(91)
            );

        check(
            "EXACT TIME INDEXING",
            exact.has_value() &&
            *exact == 3 &&
            !missing.has_value() &&
            !cache.findTimeIndex(
                start - std::chrono::seconds(1)
            ).has_value() &&
            !cache.findTimeIndex(
                end + std::chrono::seconds(1)
            ).has_value()
        );

        // --------------------------------
        // 7. 상태 ID 및 시간 일치
        // --------------------------------

        bool validMetadata = true;

        for (std::size_t i = 0;
             i < cache.getSatelliteCount();
             ++i)
        {
            for (std::size_t j = 0;
                 j < cache.getSampleCount();
                 ++j)
            {
                const auto& state =
                    cache.getState(i, j);

                if (state.noradId !=
                        satellites[i].noradId ||
                    state.timestamp !=
                        cache.getTimestamp(j))
                {
                    validMetadata = false;
                }
            }
        }

        check(
            "STATE METADATA",
            validMetadata
        );

        // --------------------------------
        // 8. 연속 메모리 레이아웃
        // --------------------------------

        bool contiguous = true;

        const auto* base =
            &cache.getState(0, 0);

        for (std::size_t i = 0;
             i < cache.getSatelliteCount();
             ++i)
        {
            for (std::size_t j = 0;
                 j < cache.getSampleCount();
                 ++j)
            {
                const auto offset =
                    i * cache.getSampleCount() + j;

                if (&cache.getState(i, j) !=
                    base + offset)
                {
                    contiguous = false;
                }
            }
        }

        check(
            "CONTIGUOUS MEMORY LAYOUT",
            contiguous
        );

        // --------------------------------
        // 9. std::span 조회 검증
        // --------------------------------

        const auto row =
            cache.getSatelliteStates(1);

        check(
            "ZERO COPY SATELLITE VIEW",
            row.size() == cache.getSampleCount() &&
            row.data() == &cache.getState(1, 0) &&
            &row[5] == &cache.getState(1, 5) &&
            &cache.getStateByNoradId(
                second.noradId, 5
            ) == &cache.getState(1, 5)
        );

        // --------------------------------
        // 10. SGP4 직접 계산 결과 비교
        // --------------------------------

        double maxPositionErrorKm = 0.0;
        double maxVelocityErrorKmS = 0.0;

        bool directAgreement = true;

        for (std::size_t i = 0;
             i < satellites.size();
             ++i)
        {
            SGP4Propagator propagator;

            propagator.initialize(
                satellites[i]
            );

            for (std::size_t j = 0;
                 j < cache.getSampleCount();
                 ++j)
            {
                const auto direct =
                    propagator.propagate(
                        cache.getTimestamp(j)
                    );

                const auto& cached =
                    cache.getState(i, j);

                const double positionError =
                    (
                        direct.position -
                        cached.position
                    ).magnitude();

                const double velocityError =
                    (
                        direct.velocity -
                        cached.velocity
                    ).magnitude();

                maxPositionErrorKm =
                    std::max(
                        maxPositionErrorKm,
                        positionError
                    );

                maxVelocityErrorKmS =
                    std::max(
                        maxVelocityErrorKmS,
                        velocityError
                    );

                if (direct.noradId != cached.noradId ||
                    direct.timestamp != cached.timestamp ||
                    positionError != 0.0 ||
                    velocityError != 0.0)
                {
                    directAgreement = false;
                }
            }
        }

        check(
            "DIRECT SGP4 AGREEMENT",
            directAgreement
        );

        // --------------------------------
        // 11. 상대 운동 계산 일치
        // --------------------------------

        SGP4Propagator primary;
        SGP4Propagator secondary;

        primary.initialize(first);
        secondary.initialize(second);

        bool relativeAgreement = true;

        for (std::size_t j = 0;
             j < cache.getSampleCount();
             ++j)
        {
            const auto direct =
                RelativeMotionCalculator::evaluate(
                    primary,
                    secondary,
                    cache.getTimestamp(j)
                );

            const auto cached =
                RelativeMotionCalculator::calculate(
                    cache.getState(0, j),
                    cache.getState(1, j)
                );

            if (direct.timestamp != cached.timestamp ||
                direct.distance != cached.distance ||
                direct.relativeSpeed !=
                    cached.relativeSpeed ||
                direct.rangeRate != cached.rangeRate ||
                direct.motionState != cached.motionState ||
                (
                    direct.relativePosition -
                    cached.relativePosition
                ).magnitude() != 0.0 ||
                (
                    direct.relativeVelocity -
                    cached.relativeVelocity
                ).magnitude() != 0.0)
            {
                relativeAgreement = false;
            }
        }

        check(
            "RELATIVE MOTION AGREEMENT",
            relativeAgreement
        );

        // --------------------------------
        // 12. 기존 탐색 엔진 시간 격자 비교
        // --------------------------------

        ConjunctionSearchConfig searchConfig;

        searchConfig.stepSeconds = 30.0;
        searchConfig.screeningThresholdKm = 100.0;
        searchConfig.timeTolerance = 0.1;

        const ConjunctionDetector detector(
            searchConfig
        );

        const auto scan =
            detector.scan(
                primary,
                secondary,
                start,
                end
            );

        bool sameGrid =
            scan.samples.size() ==
            cache.getSampleCount();

        if (sameGrid)
        {
            for (std::size_t j = 0;
                 j < scan.samples.size();
                 ++j)
            {
                if (scan.samples[j].timestamp !=
                    cache.getTimestamp(j))
                {
                    sameGrid = false;
                    break;
                }
            }
        }

        // 마지막 시간 간격이 짧은 경우도 검증
        const auto shortScan =
            detector.scan(
                primary,
                secondary,
                start,
                shortEnd
            );

        bool samePartialGrid =
            shortScan.samples.size() ==
            partial.getSampleCount();

        if (samePartialGrid)
        {
            for (std::size_t j = 0;
                 j < shortScan.samples.size();
                 ++j)
            {
                if (shortScan.samples[j].timestamp !=
                    partial.getTimestamp(j))
                {
                    samePartialGrid = false;
                    break;
                }
            }
        }

        check(
            "BASELINE TIME GRID AGREEMENT",
            sameGrid && samePartialGrid
        );

        // --------------------------------
        // 13. 메모리 및 연산 통계
        // --------------------------------

        check(
            "CACHE STATISTICS",
            stats.sgp4Evaluations == 63 &&
            stats.stateBytes ==
                63 * sizeof(SatelliteState) &&
            stats.timestampBytes ==
                21 * sizeof(TimeUtils::TimePoint) &&
            stats.stateCapacityBytes >=
                stats.stateBytes &&
            stats.timestampCapacityBytes >=
                stats.timestampBytes &&
            stats.getUncachedCoarseCalls() == 126 &&
            std::abs(
                stats.getCoarseCallReductionPercent()
                - 50.0
            ) < 1e-12
        );

        // --------------------------------
        // 14. 범위를 벗어난 인덱스 거부
        // --------------------------------

        bool satelliteRejected = false;
        bool timeRejected = false;
        bool idRejected = false;

        try
        {
            cache.getState(3, 0);
        }
        catch (const std::out_of_range&)
        {
            satelliteRejected = true;
        }

        try
        {
            cache.getState(0, 21);
        }
        catch (const std::out_of_range&)
        {
            timeRejected = true;
        }

        try
        {
            cache.getSatelliteIndex(-1);
        }
        catch (const std::out_of_range&)
        {
            idRejected = true;
        }

        check(
            "OUT OF RANGE ACCESS",
            satelliteRejected &&
            timeRejected &&
            idRejected
        );

        // --------------------------------
        // 15. 중복 NORAD ID 거부
        // --------------------------------

        bool duplicateRejected = false;

        try
        {
            const SatelliteStateCache invalid(
                {first, first},
                start,
                end,
                config
            );
        }
        catch (const std::invalid_argument&)
        {
            duplicateRejected = true;
        }

        check(
            "DUPLICATE NORAD ID",
            duplicateRejected
        );

        // --------------------------------
        // 16. 잘못된 시간 범위 및 간격
        // --------------------------------

        bool intervalRejected = false;
        bool stepRejected = false;

        try
        {
            const SatelliteStateCache invalid(
                satellites,
                end,
                start,
                config
            );
        }
        catch (const std::invalid_argument&)
        {
            intervalRejected = true;
        }

        try
        {
            auto invalidConfig = config;

            invalidConfig.stepSeconds =
                std::numeric_limits<double>::quiet_NaN();

            const SatelliteStateCache invalid(
                satellites,
                start,
                end,
                invalidConfig
            );
        }
        catch (const std::invalid_argument&)
        {
            stepRejected = true;
        }

        check(
            "INVALID TIME CONFIGURATION",
            intervalRejected &&
            stepRejected
        );

        // --------------------------------
        // 17. 시간 샘플 및 메모리 제한
        // --------------------------------

        bool sampleLimitRejected = false;
        bool memoryLimitRejected = false;

        try
        {
            auto limited = config;

            limited.maxSamples = 10;

            const SatelliteStateCache invalid(
                satellites,
                start,
                end,
                limited
            );
        }
        catch (const std::length_error&)
        {
            sampleLimitRejected = true;
        }

        try
        {
            auto limited = config;

            limited.maxPayloadBytes = 1;

            const SatelliteStateCache invalid(
                satellites,
                start,
                end,
                limited
            );
        }
        catch (const std::length_error&)
        {
            memoryLimitRejected = true;
        }

        check(
            "SAMPLE AND MEMORY LIMIT",
            sampleLimitRejected &&
            memoryLimitRejected
        );

        // --------------------------------
        // 18. 카탈로그 크기 제한
        // --------------------------------

        bool emptyRejected = false;
        bool countRejected = false;

        try
        {
            const SatelliteStateCache invalid(
                {},
                start,
                end,
                config
            );
        }
        catch (const std::invalid_argument&)
        {
            emptyRejected = true;
        }

        try
        {
            auto limited = config;

            limited.maxSatellites = 2;

            const SatelliteStateCache invalid(
                satellites,
                start,
                end,
                limited
            );
        }
        catch (const std::invalid_argument&)
        {
            countRejected = true;
        }

        check(
            "CATALOG SIZE VALIDATION",
            emptyRejected &&
            countRejected
        );

        // --------------------------------
        // 19. 최종 출력
        // --------------------------------

        std::cout
            << "\nSatellites: "
            << stats.satelliteCount << "\n"
            << "Time Samples: "
            << stats.sampleCount << "\n"
            << "Cached States: "
            << stats.stateCount << "\n"
            << "SGP4 Evaluations: "
            << stats.sgp4Evaluations << "\n"
            << "Bytes Per State: "
            << stats.bytesPerState << "\n"
            << "Payload Bytes: "
            << stats.getPayloadBytes() << "\n"
            << "Max Position Difference: "
            << maxPositionErrorKm << " km\n"
            << "Max Velocity Difference: "
            << maxVelocityErrorKmS << " km/s\n";

        std::cout
            << "\n====================================\n"
            << "      SATELLITE STATE CACHE TEST\n"
            << "====================================\n"
            << "Passed: "
            << passed << " / " << total
            << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what() << "\n";

        return 1;
    }
}