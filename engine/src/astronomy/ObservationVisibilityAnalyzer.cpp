#include "astronomy/ObservationVisibilityAnalyzer.hpp"
#include "astronomy/SolarPositionCalculator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using TimePoint = TimeUtils::TimePoint;
        using Duration = TimePoint::duration;

        // 시간 간격을 시스템 시계 단위로 변환
        Duration toClockDuration(double seconds)
        {
            using FloatingDuration =
                std::chrono::duration<long double, Duration::period>;

            const long double ticks = FloatingDuration(
                std::chrono::duration<long double>(seconds)
            ).count();

            if (ticks < 1.0L)
            {
                throw std::invalid_argument(
                    "Visibility step is below clock resolution."
                );
            }

            if (ticks >= static_cast<long double>(
                Duration::max().count()))
            {
                return Duration::max();
            }

            return Duration(
                static_cast<Duration::rep>(ticks)
            );
        }

        double toSeconds(const Duration& duration)
        {
            return std::chrono::duration<double>(
                duration
            ).count();
        }

        void validateAltitude(double altitude)
        {
            if (!std::isfinite(altitude) ||
                altitude < -90.0 || altitude > 90.0)
            {
                throw std::invalid_argument(
                    "Invalid visibility altitude."
                );
            }
        }

        // 연속된 관측 가능 구간 병합
        void appendWindow(
            std::vector<InterferenceTimeSpan>& windows,
            const TimePoint& start,
            const TimePoint& end
        )
        {
            if (!windows.empty() &&
                windows.back().endTime == start)
            {
                windows.back().endTime = end;
            }
            else
            {
                windows.push_back({start, end});
            }
        }
    }

    // 1. 생성자
    ObservationVisibilityAnalyzer::
        ObservationVisibilityAnalyzer(
            const ObservationOptimizationConfig& config
        )
        : config_(config),
          targetAnalyzer_(
              TargetVisibilityConfig{
                  config.minimumTargetAltitudeDeg
              }
          )
    {
        config_.validate();
        toClockDuration(config_.visibilityStepSeconds);
    }

    const ObservationOptimizationConfig&
    ObservationVisibilityAnalyzer::getConfig() const noexcept
    {
        return config_;
    }

    // 2. 특정 시각의 실제 관측 환경 평가
    ObservationVisibilitySample
    ObservationVisibilityAnalyzer::evaluate(
        const AstronomicalTarget& target,
        const Observer& observer,
        const TimePoint& time
    ) const
    {
        const auto& location = observer.getLocation();

        const auto visibility = targetAnalyzer_.analyze(
            target,
            location.latitude,
            location.longitude,
            time
        );

        const auto sun =
            SolarPositionCalculator::calculate(time);

        const auto solarObservation =
            SolarPositionCalculator::observe(
                sun, location
            );

        ObservationVisibilitySample sample;

        sample.timestamp = time;

        sample.targetAltitudeDeg =
            visibility.horizontal.altitudeDeg;

        sample.solarAltitudeDeg =
            solarObservation.elevation;

        sample.targetVisible =
            visibility.isEligible();

        sample.darkEnough =
            sample.solarAltitudeDeg <=
                config_.maximumSolarAltitudeDeg;

        sample.requireDarkSky =
            config_.requireDarkSky;

        return sample;
    }

    // 3. 단일 시간 범위 관측 가능성 분석
    ObservationVisibilityResult
    ObservationVisibilityAnalyzer::analyzeInterval(
        const std::string& targetId,
        const TimePoint& start,
        const TimePoint& end,
        const Evaluator& evaluator,
        std::size_t& totalEvaluations
    ) const
    {
        if (targetId.find_first_not_of(" \t\r\n") ==
            std::string::npos)
        {
            throw std::invalid_argument(
                "Target ID must not be empty."
            );
        }

        if (!evaluator)
        {
            throw std::invalid_argument(
                "Visibility evaluator must not be empty."
            );
        }

        const InterferenceTimeSpan span{start, end};
        span.validate();

        ObservationVisibilityResult result;

        result.targetId = targetId;
        result.startTime = start;
        result.endTime = end;

        result.analyzedDurationSeconds =
            span.getDurationSeconds();

        result.targetVisibilitySatisfied = true;
        result.darkSkySatisfied = true;
        result.requireDarkSky = config_.requireDarkSky;

        const Duration step =
            toClockDuration(config_.visibilityStepSeconds);

        // 3-1. 샘플 평가 및 통계 누적
        const auto evaluateSample = [&](const TimePoint& time)
        {
            if (totalEvaluations >=
                config_.maxVisibilityEvaluations)
            {
                throw std::runtime_error(
                    "Visibility evaluation budget exceeded."
                );
            }

            auto sample = evaluator(time);

            if (sample.timestamp != time)
            {
                throw std::runtime_error(
                    "Visibility sample timestamp mismatch."
                );
            }

            validateAltitude(sample.targetAltitudeDeg);
            validateAltitude(sample.solarAltitudeDeg);

            // 판정 조건은 분석기 설정을 기준으로 통일
            sample.targetVisible =
                sample.targetAltitudeDeg > 0.0 &&
                sample.targetAltitudeDeg >=
                    config_.minimumTargetAltitudeDeg;

            sample.darkEnough =
                sample.solarAltitudeDeg <=
                    config_.maximumSolarAltitudeDeg;

            sample.requireDarkSky = config_.requireDarkSky;

            ++result.evaluations;
            ++totalEvaluations;

            if (sample.isEligible())
            {
                ++result.eligibleEvaluations;
            }

            result.minimumTargetAltitudeDeg = std::min(
                result.minimumTargetAltitudeDeg,
                sample.targetAltitudeDeg
            );

            result.maximumTargetAltitudeDeg = std::max(
                result.maximumTargetAltitudeDeg,
                sample.targetAltitudeDeg
            );

            result.minimumSolarAltitudeDeg = std::min(
                result.minimumSolarAltitudeDeg,
                sample.solarAltitudeDeg
            );

            result.maximumSolarAltitudeDeg = std::max(
                result.maximumSolarAltitudeDeg,
                sample.solarAltitudeDeg
            );

            result.targetVisibilitySatisfied &=
                sample.targetVisible;

            result.darkSkySatisfied &=
                sample.darkEnough;

            return sample;
        };

        // 3-2. 시작 시각 평가
        TimePoint current = start;

        auto previous = evaluateSample(current);

        double altitudeIntegral = 0.0;

        // 3-3. 종료 시각까지 일정 간격으로 탐색
        while (current < end)
        {
            const Duration cellDuration =
                std::min(step, end - current);

            const TimePoint next =
                current + cellDuration;

            const auto sample = evaluateSample(next);

            const double cellSeconds =
                toSeconds(cellDuration);

            result.maximumSampleGapSeconds = std::max(
                result.maximumSampleGapSeconds,
                cellSeconds
            );

            // 사다리꼴 적분으로 시간 가중 평균 고도 계산
            altitudeIntegral +=
                0.5 *
                (
                    previous.targetAltitudeDeg +
                    sample.targetAltitudeDeg
                ) * cellSeconds;

            // 양쪽 경계가 모두 관측 가능할 때만
            // 해당 셀을 관측 가능 시간으로 인정
            if (previous.isEligible() &&
                sample.isEligible())
            {
                appendWindow(
                    result.eligibleWindows,
                    current,
                    next
                );
            }

            previous = sample;
            current = next;
        }

        // 3-4. 최종 통계 계산
        for (const auto& window : result.eligibleWindows)
        {
            result.eligibleDurationSeconds +=
                window.getDurationSeconds();
        }

        result.averageTargetAltitudeDeg =
            altitudeIntegral /
            result.analyzedDurationSeconds;

        result.averageTargetAltitudeDeg = std::clamp(
            result.averageTargetAltitudeDeg,
            result.minimumTargetAltitudeDeg,
            result.maximumTargetAltitudeDeg
        );

        result.eligibleDurationSeconds = std::clamp(
            result.eligibleDurationSeconds,
            0.0,
            result.analyzedDurationSeconds
        );

        return result;
    }

    // 4. 합성 데이터 기반 시간 범위 분석
    ObservationVisibilityResult
    ObservationVisibilityAnalyzer::analyze(
        const std::string& targetId,
        const TimePoint& start,
        const TimePoint& end,
        const Evaluator& evaluator
    ) const
    {
        std::size_t totalEvaluations = 0;

        return analyzeInterval(
            targetId,
            start,
            end,
            evaluator,
            totalEvaluations
        );
    }

    // 5. 실제 천체 기반 시간 범위 분석
    ObservationVisibilityResult
    ObservationVisibilityAnalyzer::analyze(
        const AstronomicalTarget& target,
        const Observer& observer,
        const TimePoint& start,
        const TimePoint& end
    ) const
    {
        return analyze(
            target.getId(),
            start,
            end,
            [&](const TimePoint& time)
            {
                return evaluate(
                    target,
                    observer,
                    time
                );
            }
        );
    }

    // 6. 합성 데이터 기반 전체 관측 세션 분석
    SessionVisibilityResult
    ObservationVisibilityAnalyzer::analyze(
        const ObservationSession& session,
        const std::string& targetId,
        const Evaluator& evaluator
    ) const
    {
        if (!evaluator)
        {
            throw std::invalid_argument(
                "Visibility evaluator must not be empty."
            );
        }

        if (targetId.find_first_not_of(" \t\r\n") ==
            std::string::npos)
        {
            throw std::invalid_argument(
                "Target ID must not be empty."
            );
        }

        SessionVisibilityResult result;

        result.sessionId = session.getId();
        result.requireDarkSky = config_.requireDarkSky;

        if (session.empty())
        {
            return result;
        }

        result.targetVisibilitySatisfied = true;
        result.darkSkySatisfied = true;

        result.exposureResults.reserve(session.size());

        double altitudeIntegral = 0.0;

        // 6-1. 개별 노출 구간 분석
        // 노출 사이의 대기 시간은 평가하지 않는다.
        for (const auto& exposure : session.getExposures())
        {
            if (exposure.getTargetId() != targetId)
            {
                throw std::invalid_argument(
                    "Exposure target ID mismatch."
                );
            }

            auto visibility = analyzeInterval(
                targetId,
                exposure.getStartTime(),
                exposure.getEndTime(),
                evaluator,
                result.evaluations
            );

            // 6-2. 고도각 통계 누적
            result.minimumTargetAltitudeDeg = std::min(
                result.minimumTargetAltitudeDeg,
                visibility.minimumTargetAltitudeDeg
            );

            result.maximumTargetAltitudeDeg = std::max(
                result.maximumTargetAltitudeDeg,
                visibility.maximumTargetAltitudeDeg
            );

            result.minimumSolarAltitudeDeg = std::min(
                result.minimumSolarAltitudeDeg,
                visibility.minimumSolarAltitudeDeg
            );

            result.maximumSolarAltitudeDeg = std::max(
                result.maximumSolarAltitudeDeg,
                visibility.maximumSolarAltitudeDeg
            );

            // 6-3. 노출 시간 통계 누적
            result.totalExposureSeconds +=
                visibility.analyzedDurationSeconds;

            result.eligibleExposureSeconds +=
                visibility.eligibleDurationSeconds;

            altitudeIntegral +=
                visibility.averageTargetAltitudeDeg *
                visibility.analyzedDurationSeconds;

            result.maximumSampleGapSeconds = std::max(
                result.maximumSampleGapSeconds,
                visibility.maximumSampleGapSeconds
            );

            // 6-4. 전체 세션 관측 조건 확인
            result.targetVisibilitySatisfied &=
                visibility.targetVisibilitySatisfied;

            result.darkSkySatisfied &=
                visibility.darkSkySatisfied;

            result.exposureResults.push_back(
                std::move(visibility)
            );
        }

        // 6-5. 전체 노출 시간 가중 평균 계산
        if (result.totalExposureSeconds > 0.0)
        {
            result.averageTargetAltitudeDeg =
                altitudeIntegral /
                result.totalExposureSeconds;

            result.averageTargetAltitudeDeg = std::clamp(
                result.averageTargetAltitudeDeg,
                result.minimumTargetAltitudeDeg,
                result.maximumTargetAltitudeDeg
            );
        }

        result.eligibleExposureSeconds = std::clamp(
            result.eligibleExposureSeconds,
            0.0,
            result.totalExposureSeconds
        );

        return result;
    }

    // 7. 실제 천체 기반 전체 관측 세션 분석
    SessionVisibilityResult
    ObservationVisibilityAnalyzer::analyze(
        const ObservationSession& session,
        const AstronomicalTarget& target,
        const Observer& observer
    ) const
    {
        return analyze(
            session,
            target.getId(),
            [&](const TimePoint& time)
            {
                return evaluate(
                    target,
                    observer,
                    time
                );
            }
        );
    }
}