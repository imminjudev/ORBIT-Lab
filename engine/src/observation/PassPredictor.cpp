
#include "observation/PassPredictor.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <stdexcept>
#include <optional>
#include <utility>
#include <chrono>

namespace orbit
{
    // 생성자
    PassPredictor::PassPredictor(
        const PassSearchConfig& config
    )
        : config_(config)
    {
        // 최소 고도각 검증
        if (!std::isfinite(config_.minElevation) ||
            config_.minElevation < 0.0 ||
            config_.minElevation >= 90.0)
        {
            throw std::invalid_argument(
                "Invalid minimum elevation"
            );
        }

        // 탐색 간격 검증
        if (!std::isfinite(config_.stepSeconds) ||
            config_.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid search step"
            );
        }

        // 경계 탐색 정밀도 검증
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
        // SGP4 궤도 계산
        const auto teme =
            propagator.propagate(time);

        // TEME -> ECEF 좌표 변환
        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

        // ECEF -> 관측자 기준 좌표 변환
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

    // 이분법 기반 경계 시각 정밀 탐색
    PassEvent PassPredictor::refineBoundary(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const PassEvent& left,
        const PassEvent& right
    ) const
    {
        PassEvent low = left;
        PassEvent high = right;

        // 시간 구간 검증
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

        // 경계가 두 시점 사이에 존재하는지 확인
        if (lowVisible == highVisible)
        {
            throw std::invalid_argument(
                "Boundary is not bracketed"
            );
        }

        constexpr int MAX_ITERATIONS = 100;

        // 이분법 반복
        for (int i = 0;
             i < MAX_ITERATIONS;
             ++i)
        {
            const double interval =
                TimeUtils::minutesBetween(
                    low.timestamp,
                    high.timestamp
                ) * 60.0;

            // 목표 정밀도 도달
            if (interval <= config_.timeTolerance)
            {
                break;
            }

            // 중간 시각 계산
            const auto midTime =
                low.timestamp
                + (high.timestamp - low.timestamp) / 2;

            // 시간 자료형의 정밀도 검사
            if (midTime <= low.timestamp ||
                midTime >= high.timestamp)
            {
                throw std::runtime_error(
                    "Time resolution limit reached"
                );
            }

            // 중간 시각의 관측 정보 계산
            const auto mid =
                evaluate(
                    propagator,
                    observer,
                    midTime
                );

            const bool midVisible =
                isVisible(mid);

            // 왼쪽과 중간 상태가 같은 경우
            if (midVisible == lowVisible)
            {
                low = mid;
            }

            // 왼쪽과 중간 상태가 다른 경우
            else
            {
                high = mid;
            }
        }

        // 최종 탐색 구간 폭 검사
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

        // 관측 기준을 충족하는 쪽의 시각 반환
        return isVisible(low) ? low : high;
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
        // 탐색 구간 검증
        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid pass search interval"
            );
        }

        // SGP4 초기화 여부 검사
        if (!propagator.isInitialized())
        {
            throw std::logic_error(
                "SGP4 is not initialized"
            );
        }

        // 초 단위를 분 단위로 변환
        const double stepMinutes =
            config_.stepSeconds / 60.0;

        // 전체 통과 결과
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

        // 최대 고도각 갱신
        auto updateMaximum =
            [](PassPrediction& pass,
               const PassEvent& event)
        {
            if (event.observation.elevation >
                pass.maxElevation
                    .observation.elevation)
            {
                pass.maxElevation = event;
            }
        };

        // 탐색 시작 시각
        auto time = start;

        // 첫 번째 관측 정보
        auto previousEvent =
            evaluate(
                propagator,
                observer,
                start
            );

        // 탐색 시작 시점에 이미 관측 가능한 경우
        if (isVisible(previousEvent))
        {
            activePass =
                createPass(
                    previousEvent,
                    true
                );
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

            // 다음 탐색 시각 계산
            if (remainingMinutes > stepMinutes)
            {
                nextTime =
                    TimeUtils::addMinutes(
                        time,
                        stepMinutes
                    );
            }

            // 무한 반복 방지
            if (nextTime <= time)
            {
                throw std::runtime_error(
                    "Search step is too small"
                );
            }

            // 현재 시각의 관측 정보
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
            // 위성 통과 시작
            if (!previousVisible && currentVisible)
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

                activePass->los = currentEvent;

                updateMaximum(
                    *activePass,
                    currentEvent
                );
            }

            // ABOVE -> ABOVE
            // 위성 통과 진행 중
            else if (previousVisible &&
                     currentVisible)
            {
                activePass->los = currentEvent;

                updateMaximum(
                    *activePass,
                    currentEvent
                );
            }

            // ABOVE -> BELOW
            // 위성 통과 종료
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

                updateMaximum(
                    *activePass,
                    los
                );

                // 통과 결과 저장
                passes.push_back(
                    std::move(*activePass)
                );

                // 현재 통과 초기화
                activePass.reset();
            }

            // 이전 상태 갱신
            previousEvent = currentEvent;

            time = nextTime;
        }

        // 탐색 종료 시에도 위성이 통과 중인 경우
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
