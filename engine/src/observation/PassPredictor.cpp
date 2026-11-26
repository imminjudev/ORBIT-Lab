
#include "observation/PassPredictor.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <stdexcept>
#include <optional>
#include <utility>
#include <chrono>
#include <algorithm>

namespace orbit
{
    // 생성자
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

    // 탐색 설정 반환
    const PassSearchConfig&
    PassPredictor::getConfig() const
    {
        return config_;
    }

    // 특정 시점의 관측 정보 계산
    PassEvent PassPredictor::evaluate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const TimeUtils::TimePoint& time
    ) const
    {
        const auto teme =
            propagator.propagate(time);

        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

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

    // 최소 고도각 충족 여부
    bool PassPredictor::isVisible(
        const PassEvent& event
    ) const
    {
        return event.observation.elevation
            >= config_.minElevation;
    }

    // 이분법 기반 AOS / LOS 경계 탐색
    PassEvent PassPredictor::refineBoundary(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const PassEvent& left,
        const PassEvent& right
    ) const
    {
        PassEvent low = left;
        PassEvent high = right;

        if (low.timestamp >= high.timestamp)
        {
            throw std::invalid_argument(
                "Invalid boundary interval"
            );
        }

        const bool lowVisible =
            isVisible(low);

        const bool highVisible =
            isVisible(high);

        if (lowVisible == highVisible)
        {
            throw std::invalid_argument(
                "Boundary is not bracketed"
            );
        }

        constexpr int MAX_ITERATIONS = 100;

        for (int i = 0;
             i < MAX_ITERATIONS;
             ++i)
        {
            const double interval =
                TimeUtils::minutesBetween(
                    low.timestamp,
                    high.timestamp
                ) * 60.0;

            if (interval <= config_.timeTolerance)
            {
                break;
            }

            const auto midTime =
                low.timestamp
                + (high.timestamp - low.timestamp) / 2;

            if (midTime <= low.timestamp ||
                midTime >= high.timestamp)
            {
                throw std::runtime_error(
                    "Time resolution limit reached"
                );
            }

            const auto mid =
                evaluate(
                    propagator,
                    observer,
                    midTime
                );

            const bool midVisible =
                isVisible(mid);

            if (midVisible == lowVisible)
            {
                low = mid;
            }
            else
            {
                high = mid;
            }
        }

        const double finalInterval =
            TimeUtils::minutesBetween(
                low.timestamp,
                high.timestamp
            ) * 60.0;

        if (finalInterval > config_.timeTolerance)
        {
            throw std::runtime_error(
                "Boundary refinement did not converge"
            );
        }

        return isVisible(low) ? low : high;
    }

    // 삼분 탐색 기반 극값 계산
    PassEvent PassPredictor::refineExtremum(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const PassEvent& initialBest,
        ExtremumType type
    ) const
    {
        if (start > end ||
            initialBest.timestamp < start ||
            initialBest.timestamp > end)
        {
            throw std::invalid_argument(
                "Invalid extremum search interval"
            );
        }

        if (start == end)
        {
            return evaluate(
                propagator,
                observer,
                start
            );
        }

        auto left = start;
        auto right = end;

        // 기존 최적 샘플 보존
        PassEvent best = initialBest;

        // 비교할 목적 함수 선택
        auto score =
            [type](const PassEvent& event)
        {
            if (type ==
                ExtremumType::MaximumElevation)
            {
                return event.observation.elevation;
            }

            // 거리 최소화를 음수 거리 최대화로 변환
            return -event.observation.range;
        };

        // 현재 최적 결과 갱신
        auto updateBest =
            [&](const PassEvent& event)
        {
            if (score(event) > score(best))
            {
                best = event;
            }
        };

        // 탐색 구간 양 끝 검사
        updateBest(
            evaluate(propagator, observer, left)
        );

        updateBest(
            evaluate(propagator, observer, right)
        );

        constexpr int MAX_ITERATIONS = 100;

        // 삼분 탐색
        for (int i = 0;
             i < MAX_ITERATIONS;
             ++i)
        {
            const double interval =
                TimeUtils::minutesBetween(
                    left,
                    right
                ) * 60.0;

            // 목표 시간 정밀도 도달
            if (interval <= config_.timeTolerance)
            {
                break;
            }

            // 탐색 구간을 세 부분으로 분할
            const auto third =
                (right - left) / 3;

            const auto m1 = left + third;
            const auto m2 = right - third;

            // 시간 자료형의 정밀도 검사
            if (m1 <= left ||
                m2 >= right ||
                m1 >= m2)
            {
                throw std::runtime_error(
                    "Extremum time resolution limit"
                );
            }

            // 첫 번째 지점 관측 정보
            const auto event1 =
                evaluate(
                    propagator,
                    observer,
                    m1
                );

            // 두 번째 지점 관측 정보
            const auto event2 =
                evaluate(
                    propagator,
                    observer,
                    m2
                );

            updateBest(event1);
            updateBest(event2);

            const double value1 = score(event1);
            const double value2 = score(event2);

            // 최댓값이 오른쪽에 있는 경우
            if (value1 < value2)
            {
                left = m1;
            }

            // 최댓값이 왼쪽에 있는 경우
            else if (value1 > value2)
            {
                right = m2;
            }

            // 두 값이 같은 경우
            else
            {
                left = m1;
                right = m2;
            }
        }

        const double finalInterval =
            TimeUtils::minutesBetween(
                left,
                right
            ) * 60.0;

        if (finalInterval > config_.timeTolerance)
        {
            throw std::runtime_error(
                "Extremum refinement did not converge"
            );
        }

        // 최종 구간의 양 끝과 중간값 검사
        const auto middle =
            left + (right - left) / 2;

        updateBest(
            evaluate(propagator, observer, left)
        );

        updateBest(
            evaluate(propagator, observer, middle)
        );

        updateBest(
            evaluate(propagator, observer, right)
        );

        return best;
    }

    // 위성 통과 결과 정밀화
    void PassPredictor::finalizePass(
        const SGP4Propagator& propagator,
        const Observer& observer,
        PassPrediction& pass
    ) const
    {
        const double stepMinutes =
            config_.stepSeconds / 60.0;

        // 최대 고도각 샘플 주변 탐색 구간
        const auto maxStart = std::max(
            pass.aos.timestamp,
            TimeUtils::addMinutes(
                pass.maxElevation.timestamp,
                -stepMinutes
            )
        );

        const auto maxEnd = std::min(
            pass.los.timestamp,
            TimeUtils::addMinutes(
                pass.maxElevation.timestamp,
                stepMinutes
            )
        );

        // 최대 고도각 정밀 계산
        pass.maxElevation =
            refineExtremum(
                propagator,
                observer,
                maxStart,
                maxEnd,
                pass.maxElevation,
                ExtremumType::MaximumElevation
            );

        // 최근접 거리 샘플 주변 탐색
        const PassEvent rangeSeed =
            pass.closestApproach.value_or(
                pass.maxElevation
            );

        const auto rangeStart = std::max(
            pass.aos.timestamp,
            TimeUtils::addMinutes(
                rangeSeed.timestamp,
                -stepMinutes
            )
        );

        const auto rangeEnd = std::min(
            pass.los.timestamp,
            TimeUtils::addMinutes(
                rangeSeed.timestamp,
                stepMinutes
            )
        );

        // 최근접 거리 정밀 계산
        pass.closestApproach =
            refineExtremum(
                propagator,
                observer,
                rangeStart,
                rangeEnd,
                rangeSeed,
                ExtremumType::MinimumRange
            );
    }

    // 위성 통과 탐색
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

        const double stepMinutes =
            config_.stepSeconds / 60.0;

        std::vector<PassPrediction> passes;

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
            pass.closestApproach = event;

            pass.minElevation =
                config_.minElevation;

            pass.clippedAtStart = clipped;

            return pass;
        };

        // 최대 고도각 및 최소 거리 샘플 갱신
        auto updateExtrema =
            [](PassPrediction& pass,
               const PassEvent& event)
        {
            // 최대 고도각 갱신
            if (event.observation.elevation >
                pass.maxElevation
                    .observation.elevation)
            {
                pass.maxElevation = event;
            }

            // 최소 거리 갱신
            if (!pass.closestApproach.has_value() ||
                event.observation.range <
                pass.closestApproach
                    ->observation.range)
            {
                pass.closestApproach = event;
            }
        };

        auto time = start;

        auto previousEvent =
            evaluate(
                propagator,
                observer,
                start
            );

        // 시작 시점에 이미 위성이 관측 범위 내
        if (isVisible(previousEvent))
        {
            activePass =
                createPass(
                    previousEvent,
                    true
                );
        }

        // 전체 시간 구간 순차 탐색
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

            const bool previousVisible =
                isVisible(previousEvent);

            const bool currentVisible =
                isVisible(currentEvent);

            // BELOW -> ABOVE
            if (!previousVisible &&
                 currentVisible)
            {
                const auto aos =
                    refineBoundary(
                        propagator,
                        observer,
                        previousEvent,
                        currentEvent
                    );

                activePass =
                    createPass(aos, false);

                activePass->los =
                    currentEvent;

                updateExtrema(
                    *activePass,
                    currentEvent
                );
            }

            // ABOVE -> ABOVE
            else if (previousVisible &&
                     currentVisible)
            {
                activePass->los =
                    currentEvent;

                updateExtrema(
                    *activePass,
                    currentEvent
                );
            }

            // ABOVE -> BELOW
            else if (previousVisible &&
                     !currentVisible)
            {
                const auto los =
                    refineBoundary(
                        propagator,
                        observer,
                        previousEvent,
                        currentEvent
                    );

                activePass->los = los;

                updateExtrema(
                    *activePass,
                    los
                );

                // 최대 고도각 및 최근접 거리 정밀화
                finalizePass(
                    propagator,
                    observer,
                    *activePass
                );

                passes.push_back(
                    std::move(*activePass)
                );

                activePass.reset();
            }

            previousEvent = currentEvent;

            time = nextTime;
        }

        // 탐색 종료 시에도 통과가 진행 중
        if (activePass.has_value())
        {
            activePass->clippedAtEnd = true;

            finalizePass(
                propagator,
                observer,
                *activePass
            );

            passes.push_back(
                std::move(*activePass)
            );
        }

        return passes;
    }
}
