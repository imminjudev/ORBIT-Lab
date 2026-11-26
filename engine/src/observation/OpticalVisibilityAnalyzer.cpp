
#include "observation/OpticalVisibilityAnalyzer.hpp"

#include "coordinates/CoordinateTransform.hpp"

#include "astronomy/SolarPositionCalculator.hpp"
#include "astronomy/EclipseCalculator.hpp"

#include <cmath>
#include <stdexcept>
#include <optional>
#include <utility>
#include <chrono>
#include <iterator>

namespace orbit
{
    // 생성자
    OpticalVisibilityAnalyzer::
    OpticalVisibilityAnalyzer(
        const OpticalVisibilityConfig& config
    )
        : config_(config)
    {
        // 최소 위성 고도각 검증
        if (!std::isfinite(config_.minElevation) ||
            config_.minElevation < 0.0 ||
            config_.minElevation >= 90.0)
        {
            throw std::invalid_argument(
                "Invalid minimum satellite elevation"
            );
        }

        // 최대 태양 고도각 검증
        if (!std::isfinite(
                config_.maxSolarElevation
            ) ||
            config_.maxSolarElevation < -90.0 ||
            config_.maxSolarElevation > 90.0)
        {
            throw std::invalid_argument(
                "Invalid maximum solar elevation"
            );
        }

        // 최소 조명 비율 검증
        if (!std::isfinite(
                config_.minIllumination
            ) ||
            config_.minIllumination <= 0.0 ||
            config_.minIllumination > 1.0)
        {
            throw std::invalid_argument(
                "Invalid minimum illumination"
            );
        }

        // 탐색 간격 검증
        if (!std::isfinite(config_.stepSeconds) ||
            config_.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid optical search step"
            );
        }

        // 시간 정밀도 검증
        if (!std::isfinite(config_.timeTolerance) ||
            config_.timeTolerance <= 0.0 ||
            config_.timeTolerance >
                config_.stepSeconds)
        {
            throw std::invalid_argument(
                "Invalid optical time tolerance"
            );
        }
    }

    // 분석 설정 반환
    const OpticalVisibilityConfig&
    OpticalVisibilityAnalyzer::getConfig() const
    {
        return config_;
    }

    // 특정 시점의 광학 관측 상태 계산
    OpticalVisibilityState
    OpticalVisibilityAnalyzer::evaluate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const TimeUtils::TimePoint& time
    ) const
    {
        // 1. 위성 궤도 계산
        const auto satellite =
            propagator.propagate(time);

        // 2. TEME -> ECEF
        const auto ecef =
            CoordinateTransform::temeToECEF(
                satellite
            );

        // 3. 위성의 관측 방향 계산
        const auto satelliteObservation =
            CoordinateTransform::ecefToTopocentric(
                ecef.position,
                observer.getLocation()
            );

        // 4. 태양 위치 계산
        const auto sun =
            SolarPositionCalculator::calculate(
                time
            );

        // 5. 관측자 기준 태양 위치
        const auto solarObservation =
            SolarPositionCalculator::observe(
                sun,
                observer.getLocation()
            );

        // 6. 위성 조명 상태 계산
        const auto eclipse =
            EclipseCalculator::calculate(
                satellite,
                sun
            );

        // 7. 결과 객체 생성
        OpticalVisibilityState result;

        result.timestamp = time;

        result.satelliteObservation =
            satelliteObservation;

        result.solarObservation =
            solarObservation;

        result.eclipseState =
            eclipse;

        // 8. 위성 고도각 조건
        result.elevationSatisfied =
            satelliteObservation.elevation
            >= config_.minElevation;

        // 9. 어두움 조건
        result.darknessSatisfied =
            solarObservation.elevation
            <= config_.maxSolarElevation;

        // 10. 위성 조명 조건
        result.illuminationSatisfied =
            eclipse.illuminationFraction
            >= config_.minIllumination;

        return result;
    }

    // 이분법 기반 관측 경계 탐색
    OpticalVisibilityState
    OpticalVisibilityAnalyzer::refineBoundary(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const OpticalVisibilityState& left,
        const OpticalVisibilityState& right
    ) const
    {
        auto low = left;
        auto high = right;

        if (low.timestamp >= high.timestamp)
        {
            throw std::invalid_argument(
                "Invalid optical boundary interval"
            );
        }

        const bool lowVisible =
            low.isVisible();

        if (lowVisible == high.isVisible())
        {
            throw std::invalid_argument(
                "Optical boundary is not bracketed"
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

            // 중간 시각 계산
            const auto midTime =
                low.timestamp
                + (high.timestamp - low.timestamp)
                    / 2;

            if (midTime <= low.timestamp ||
                midTime >= high.timestamp)
            {
                throw std::runtime_error(
                    "Optical time resolution limit"
                );
            }

            // 중간 지점의 광학 관측 상태
            const auto mid =
                evaluate(
                    propagator,
                    observer,
                    midTime
                );

            // 경계가 포함된 구간 유지
            if (mid.isVisible() == lowVisible)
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

        if (finalInterval >
            config_.timeTolerance)
        {
            throw std::runtime_error(
                "Optical boundary did not converge"
            );
        }

        // 모든 관측 조건을 충족하는 경계 반환
        return low.isVisible()
            ? low
            : high;
    }

    // 하나의 위성 통과 분석
    std::vector<OpticalObservationWindow>
    OpticalVisibilityAnalyzer::analyzePass(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const PassPrediction& pass
    ) const
    {
        if (!propagator.isInitialized())
        {
            throw std::logic_error(
                "SGP4 is not initialized"
            );
        }

        if (pass.aos.timestamp >
            pass.los.timestamp)
        {
            throw std::invalid_argument(
                "Invalid pass interval"
            );
        }

        // 이전 통과 탐색에서 제외된 구간 방지
        if (config_.minElevation <
            pass.minElevation)
        {
            throw std::invalid_argument(
                "Optical minimum elevation is below "
                "the pass search threshold"
            );
        }

        if (pass.observerName !=
            observer.getName())
        {
            throw std::invalid_argument(
                "Observer name does not match pass"
            );
        }

        const auto start =
            pass.aos.timestamp;

        const auto end =
            pass.los.timestamp;

        const double stepMinutes =
            config_.stepSeconds / 60.0;

        std::vector<OpticalObservationWindow>
            windows;

        // 현재 탐색 중인 관측 후보 구간
        std::optional<OpticalObservationWindow>
            activeWindow;

        // 신규 관측 후보 구간 생성
        auto createWindow =
            [&](const OpticalVisibilityState& state,
                bool clipped)
        {
            OpticalObservationWindow window;

            window.noradId =
                pass.noradId;

            window.satelliteName =
                pass.satelliteName;

            window.observerName =
                observer.getName();

            window.start = state;
            window.end = state;

            window.bestObservation =
                state;

            window.clippedAtStart =
                clipped;

            return window;
        };

        // 가장 높은 고도각 샘플 갱신
        auto updateBest =
            [](OpticalObservationWindow& window,
               const OpticalVisibilityState& state)
        {
            if (state.satelliteObservation.elevation >
                window.bestObservation
                    .satelliteObservation.elevation)
            {
                window.bestObservation =
                    state;
            }
        };

        // 광학 관측 구간 확정
        auto saveWindow =
            [&](OpticalObservationWindow& window)
        {
            // 기존 PassPredictor의 정밀 최대
            // 고도각 시점도 추가로 검사
            const auto peakTime =
                pass.maxElevation.timestamp;

            if (peakTime >= window.start.timestamp &&
                peakTime <= window.end.timestamp)
            {
                const auto peak =
                    evaluate(
                        propagator,
                        observer,
                        peakTime
                    );

                if (peak.isVisible())
                {
                    updateBest(window, peak);
                }
            }

            // 양의 지속 시간을 가진 구간만 저장
            if (window.end.timestamp >
                window.start.timestamp)
            {
                windows.push_back(
                    std::move(window)
                );
            }
        };

        auto time = start;

        // 첫 번째 관측 상태
        auto previous =
            evaluate(
                propagator,
                observer,
                time
            );

        // 시작부터 관측 조건이 충족된 경우
        if (previous.isVisible())
        {
            activeWindow =
                createWindow(previous, true);
        }

        // 전체 위성 통과 구간 탐색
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
                    "Optical search step is too small"
                );
            }

            const auto current =
                evaluate(
                    propagator,
                    observer,
                    nextTime
                );

            const bool previousVisible =
                previous.isVisible();

            const bool currentVisible =
                current.isVisible();

            // NOT VISIBLE -> VISIBLE
            if (!previousVisible &&
                 currentVisible)
            {
                const auto boundary =
                    refineBoundary(
                        propagator,
                        observer,
                        previous,
                        current
                    );

                activeWindow =
                    createWindow(
                        boundary,
                        false
                    );

                activeWindow->end =
                    current;

                updateBest(
                    *activeWindow,
                    current
                );
            }

            // VISIBLE -> VISIBLE
            else if (previousVisible &&
                     currentVisible)
            {
                activeWindow->end =
                    current;

                updateBest(
                    *activeWindow,
                    current
                );
            }

            // VISIBLE -> NOT VISIBLE
            else if (previousVisible &&
                     !currentVisible)
            {
                const auto boundary =
                    refineBoundary(
                        propagator,
                        observer,
                        previous,
                        current
                    );

                activeWindow->end =
                    boundary;

                updateBest(
                    *activeWindow,
                    boundary
                );

                // 광학 관측 후보 구간 저장
                saveWindow(*activeWindow);

                activeWindow.reset();
            }

            previous = current;

            time = nextTime;
        }

        // 통과 종료 시에도 광학 관측 조건 충족
        if (activeWindow.has_value())
        {
            activeWindow->clippedAtEnd =
                true;

            saveWindow(*activeWindow);
        }

        return windows;
    }

    // 여러 위성 통과 분석
    std::vector<OpticalObservationWindow>
    OpticalVisibilityAnalyzer::analyzePasses(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const std::vector<PassPrediction>& passes
    ) const
    {
        std::vector<OpticalObservationWindow>
            result;

        for (const auto& pass : passes)
        {
            auto windows =
                analyzePass(
                    propagator,
                    observer,
                    pass
                );

            // 불필요한 객체 복사를 줄이기 위해
            // 이동 반복자 사용
            result.insert(
                result.end(),
                std::make_move_iterator(
                    windows.begin()
                ),
                std::make_move_iterator(
                    windows.end()
                )
            );
        }

        return result;
    }
}
