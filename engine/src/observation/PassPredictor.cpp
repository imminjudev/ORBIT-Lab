
#include "observation/PassPredictor.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <stdexcept>
#include <optional>
#include <utility>

namespace orbit
{
    PassPredictor::PassPredictor(
        const PassSearchConfig& config
    )
        : config_(config)
    {
        if (!std::isfinite(config_.minElevation) ||
            config_.minElevation < 0.0 ||
            config_.minElevation >= 90.0)
        {
            throw std::invalid_argument(
                "Invalid minimum elevation"
            );
        }

        if (!std::isfinite(config_.stepSeconds) ||
            config_.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid search step"
            );
        }

        if (!std::isfinite(config_.timeTolerance) ||
            config_.timeTolerance <= 0.0 ||
            config_.timeTolerance >
                config_.stepSeconds)
        {
            throw std::invalid_argument(
                "Invalid time tolerance"
            );
        }
    }

    const PassSearchConfig&
    PassPredictor::getConfig() const
    {
        return config_;
    }

    PassEvent PassPredictor::evaluate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const TimeUtils::TimePoint& time
    ) const
    {
        // Step 1. Orbit propagation
        const auto teme =
            propagator.propagate(time);

        // Step 2. TEME -> ECEF
        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

        // Step 3. Observer-relative coordinates
        const auto observation =
            CoordinateTransform::ecefToTopocentric(
                ecef.position,
                observer.getLocation()
            );

        return PassEvent{
            time,
            observation
        };
    }

    bool PassPredictor::isVisible(
        const PassEvent& event
    ) const
    {
        return event.observation.elevation
            >= config_.minElevation;
    }


    std::vector<PassPrediction>
    PassPredictor::predictPasses(
        const SGP4Propagator& propagator,
        const Observer& observer,
        int noradId,
        const std::string& satelliteName,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        // 탐색 구간 검증
        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid pass search interval"
            );
        }

        if (!propagator.isInitialized())
        {
            throw std::logic_error(
                "SGP4 is not initialized"
            );
        }

        // 탐색 간격 변환
        const double stepMinutes =
            config_.stepSeconds / 60.0;

        // 통과 결과 목록
        std::vector<PassPrediction> passes;

        // 현재 탐색 중인 통과
        std::optional<PassPrediction> activePass;

        // 새로운 통과 객체 생성
        auto createPass =
            [&](const PassEvent& event,
                bool clipped)
        {
            PassPrediction pass;

            pass.noradId = noradId;
            pass.satelliteName = satelliteName;
            pass.observerName = observer.getName();

            pass.aos = event;
            pass.los = event;
            pass.maxElevation = event;

            pass.minElevation =
                config_.minElevation;

            pass.clippedAtStart = clipped;

            return pass;
        };

        // 첫 번째 시점 계산
        auto time = start;

        const auto firstEvent =
            evaluate(
                propagator,
                observer,
                time
            );

        // 탐색 시작 시 이미 위성이 기준 고도각 이상
        if (isVisible(firstEvent))
        {
            activePass =
                createPass(firstEvent, true);
        }

        // 순차 탐색
        while (time < end)
        {
            const double remainingMinutes =
                TimeUtils::minutesBetween(
                    time,
                    end
                );

            auto nextTime = end;

            if (remainingMinutes > stepMinutes)
            {
                nextTime =
                    TimeUtils::addMinutes(
                        time,
                        stepMinutes
                    );
            }

            // 너무 작은 시간 간격으로 인한
            // 무한 반복 방지
            if (nextTime <= time)
            {
                throw std::runtime_error(
                    "Search step is too small"
                );
            }

            const auto currentEvent =
                evaluate(
                    propagator,
                    observer,
                    nextTime
                );

            const bool visible =
                isVisible(currentEvent);

            if (visible)
            {
                // BELOW -> ABOVE
                if (!activePass.has_value())
                {
                    activePass =
                        createPass(
                            currentEvent,
                            false
                        );
                }

                // ABOVE -> ABOVE
                else
                {
                    activePass->los =
                        currentEvent;

                    // 최대 고도각 갱신
                    if (currentEvent.observation.elevation >
                        activePass->maxElevation
                            .observation.elevation)
                    {
                        activePass->maxElevation =
                            currentEvent;
                    }
                }
            }

            // ABOVE -> BELOW
            else if (activePass.has_value())
            {
                // 현재는 마지막 기준 충족 시점을
                // 근사 LOS로 사용한다.
                passes.push_back(
                    std::move(*activePass)
                );

                activePass.reset();
            }

            time = nextTime;
        }

        // 탐색 종료 시점에도 통과 중인 경우
        if (activePass.has_value())
        {
            activePass->clippedAtEnd = true;

            passes.push_back(
                std::move(*activePass)
            );
        }

        return passes;
    }

}
