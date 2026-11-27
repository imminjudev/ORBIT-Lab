#include "optimization/SpatialTemporalScreener.hpp"

#include "optimization/SpatialGrid3D.hpp"
#include "optimization/SpatialHash3D.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        double elapsedMs(Clock::time_point start)
        {
            return std::chrono::duration<
                double, std::milli
            >(Clock::now() - start).count();
        }

        double distance(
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
    }

    double TemporalMotionBound::expandedRadiusKm(
        double thresholdKm,
        double maxSpeedKmS,
        double maxStepSeconds,
        double marginKm
    )
    {
        if (!std::isfinite(thresholdKm) ||
            thresholdKm < 0.0 ||
            !std::isfinite(maxSpeedKmS) ||
            maxSpeedKmS <= 0.0 ||
            !std::isfinite(maxStepSeconds) ||
            maxStepSeconds <= 0.0 ||
            !std::isfinite(marginKm) ||
            marginKm < 0.0)
        {
            throw std::invalid_argument(
                "Invalid temporal motion bound"
            );
        }

        const double radius =
            thresholdKm +
            maxSpeedKmS * maxStepSeconds +
            marginKm;

        if (!std::isfinite(radius) ||
            radius <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid expanded radius"
            );
        }

        // 부동소수점 반올림을 고려한 외향 확장.
        const double expanded = std::nextafter(
            radius,
            std::numeric_limits<double>::infinity()
        );

        if (!std::isfinite(expanded))
        {
            throw std::invalid_argument(
                "Expanded radius overflow"
            );
        }

        return expanded;
    }

    double
    SpatialTemporalStatistics::getPairReductionPercent()
        const
    {
        if (totalPairs == 0)
        {
            return 0.0;
        }

        return 100.0 *
            static_cast<double>(prunedPairs) /
            static_cast<double>(totalPairs);
    }

    SpatialTemporalScreener::SpatialTemporalScreener(
        const SpatialTemporalConfig& config
    )
        : config_(config)
    {
        if (config_.assumedMaxSpeedKmS &&
            (!std::isfinite(
                *config_.assumedMaxSpeedKmS
            ) ||
            *config_.assumedMaxSpeedKmS <= 0.0))
        {
            throw std::invalid_argument(
                "Invalid assumed speed bound"
            );
        }

        if (!std::isfinite(config_.numericalMarginKm) ||
            config_.numericalMarginKm < 0.0 ||
            config_.hashMinSatellites < 2 ||
            !std::isfinite(config_.maxLoadFactor) ||
            config_.maxLoadFactor < 0.25f ||
            config_.maxLoadFactor > 2.0f)
        {
            throw std::invalid_argument(
                "Invalid screening configuration"
            );
        }

        switch (config_.mode)
        {
            case SpatialScreeningMode::Auto:
            case SpatialScreeningMode::BruteForce:
            case SpatialScreeningMode::SpatialHash:
                break;

            default:
                throw std::invalid_argument(
                    "Unknown screening mode"
                );
        }
    }

    const SpatialTemporalConfig&
    SpatialTemporalScreener::getConfig() const
    {
        return config_;
    }

    SpatialTemporalScreeningResult
    SpatialTemporalScreener::screen(
        const SatelliteStateCache& cache,
        double thresholdKm
    ) const
    {
        const auto begin = Clock::now();

        if (!std::isfinite(thresholdKm) ||
            thresholdKm < 0.0)
        {
            throw std::invalid_argument(
                "Invalid screening threshold"
            );
        }

        const std::size_t n =
            cache.getSatelliteCount();

        const std::size_t m =
            cache.getSampleCount();

        if (n < 2 || n > 1000 || m < 2)
        {
            throw std::invalid_argument(
                "Unsupported screening dimensions"
            );
        }

        SpatialTemporalScreeningResult result;
        auto& stats = result.statistics;

        stats.totalPairs = n * (n - 1) / 2;
        stats.totalSnapshots = m;

        // 각 쌍의 후보 등록 여부.
        // 입력 인덱스를 기준으로 하므로 결과 순서가 고정됨.
        std::vector<unsigned char> selected(
            n * n, 0
        );

        std::size_t selectedCount = 0;

        const auto fallback =
            [&](const std::string& reason)
            {
                stats.fallbackToAllPairs = true;
                stats.fallbackReason = reason;
            };

        // 실제 최대 샘플 간격 확인.
        // 마지막 부분 구간도 처리함.
        for (std::size_t t = 1; t < m; ++t)
        {
            const double dt =
                std::chrono::duration<double>(
                    cache.getTimestamp(t) -
                    cache.getTimestamp(t - 1)
                ).count();

            if (!std::isfinite(dt) || dt <= 0.0)
            {
                throw std::logic_error(
                    "Invalid cache time grid"
                );
            }

            stats.maxStepSeconds =
                std::max(stats.maxStepSeconds, dt);
        }

        // 속도 상한의 필요조건 검사.
        // 샘플 속도와 구간 양 끝점 사이 이동량을 검사하되,
        // 연속 시간의 속도 상한을 증명하는 것은 아님.
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto states =
                cache.getSatelliteStates(i);

            for (std::size_t t = 0; t < m; ++t)
            {
                const auto& state = states[t];

                const double speed = std::hypot(
                    state.velocity.getX(),
                    state.velocity.getY(),
                    state.velocity.getZ()
                );

                if (!std::isfinite(speed))
                {
                    throw std::runtime_error(
                        "Non-finite cached velocity"
                    );
                }

                stats.observedMaxSpeedKmS =
                    std::max(
                        stats.observedMaxSpeedKmS,
                        speed
                    );

                if (!config_.assumedMaxSpeedKmS)
                {
                    continue;
                }

                const double bound =
                    *config_.assumedMaxSpeedKmS;

                if (speed > bound)
                {
                    fallback(
                        "Sampled speed exceeds assumed bound"
                    );
                }

                if (t > 0)
                {
                    const double dt =
                        std::chrono::duration<double>(
                            cache.getTimestamp(t) -
                            cache.getTimestamp(t - 1)
                        ).count();

                    const double displacement =
                        distance(
                            states[t - 1].position,
                            state.position
                        );

                    if (!std::isfinite(displacement))
                    {
                        throw std::runtime_error(
                            "Non-finite displacement"
                        );
                    }

                    if (displacement >
                        bound * dt +
                        config_.numericalMarginKm)
                    {
                        fallback(
                            "Sample displacement exceeds bound"
                        );
                    }
                }
            }
        }

        if (!config_.assumedMaxSpeedKmS)
        {
            fallback(
                "No continuous speed bound assumed"
            );
        }

        if (!stats.fallbackToAllPairs)
        {
            try
            {
                stats.expandedRadiusKm =
                    TemporalMotionBound::expandedRadiusKm(
                        thresholdKm,
                        *config_.assumedMaxSpeedKmS,
                        stats.maxStepSeconds,
                        config_.numericalMarginKm
                    );
            }
            catch (const std::invalid_argument&)
            {
                fallback("Invalid expanded search radius");
            }
        }

        if (!stats.fallbackToAllPairs)
        {
            stats.usedHash =
                config_.mode ==
                    SpatialScreeningMode::SpatialHash ||
                (
                    config_.mode ==
                        SpatialScreeningMode::Auto &&
                    n >= config_.hashMinSatellites
                );

            std::unordered_map<int, std::size_t>
                indexById;

            indexById.reserve(n);

            for (std::size_t i = 0; i < n; ++i)
            {
                indexById.emplace(
                    cache.getNoradId(i), i
                );
            }

            std::vector<SpatialPoint> points;
            points.reserve(n);

            for (std::size_t t = 0; t < m; ++t)
            {
                points.clear();

                for (std::size_t i = 0; i < n; ++i)
                {
                    const auto& state =
                        cache.getState(i, t);

                    points.push_back({
                        state.noradId,
                        state.position
                    });
                }

                SpatialSearchResult search;

                if (stats.usedHash)
                {
                    try
                    {
                        const SpatialHash3D grid(
                            points,
                            stats.expandedRadiusKm,
                            config_.maxLoadFactor
                        );

                        search = grid.findPairs(
                            stats.expandedRadiusKm
                        );
                    }
                    catch (const std::invalid_argument&)
                    {
                        fallback(
                            "Hash configuration unsupported"
                        );
                        break;
                    }
                    catch (const std::out_of_range&)
                    {
                        fallback(
                            "Hash coordinate range exceeded"
                        );
                        break;
                    }
                }
                else
                {
                    search =
                        SpatialGrid3D::bruteForce(
                            points,
                            stats.expandedRadiusKm
                        );
                }

                ++stats.searchedSnapshots;

                stats.screeningDistanceChecks +=
                    search.distanceChecks;

                stats.screeningCellLookups +=
                    search.cellLookups;

                for (const auto& pair : search.pairs)
                {
                    auto i =
                        indexById.at(pair.primaryId);

                    auto j =
                        indexById.at(pair.secondaryId);

                    if (i > j)
                    {
                        std::swap(i, j);
                    }

                    auto& mark = selected[i * n + j];

                    if (!mark)
                    {
                        mark = 1;
                        ++selectedCount;
                    }
                }

                // 이미 모든 쌍이 후보이면
                // 추가적인 공간 탐색은 필요하지 않음.
                if (selectedCount == stats.totalPairs)
                {
                    break;
                }
            }
        }

        // 후보와 제외된 쌍을 각각 기록.
        for (std::size_t i = 0; i < n; ++i)
        {
            for (std::size_t j = i + 1; j < n; ++j)
            {
                if (stats.fallbackToAllPairs ||
                    selected[i * n + j])
                {
                    result.candidates.push_back({i, j});
                }
                else
                {
                    result.pruned.push_back({i, j});
                }
            }
        }

        stats.candidatePairs =
            result.candidates.size();

        stats.prunedPairs =
            result.pruned.size();

        stats.screeningTimeMs =
            elapsedMs(begin);

        return result;
    }
}