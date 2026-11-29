#include "astronomy/BrightnessInterferenceAnalyzer.hpp"
#include "astronomy/InterferenceIntervalMerger.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using TimePoint = TimeUtils::TimePoint;
        using Duration = TimePoint::duration;
        using Merger = InterferenceIntervalMerger;

        using Evaluator =
            BrightnessInterferenceAnalyzer::Evaluator;

        using PropagatorCatalog =
            BrightnessInterferenceAnalyzer::PropagatorCatalog;

        // 1. 샘플링 간격을 시스템 시계 단위로 변환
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
                    "Sampling step is below clock resolution."
                );
            }

            if (
                ticks >= static_cast<long double>(
                    Duration::max().count()
                )
            )
            {
                return Duration::max();
            }

            return Duration(
                static_cast<Duration::rep>(ticks)
            );
        }

        // 2. 평가 함수의 밝기 설정 일치 여부 검사
        bool sameBrightnessConfig(
            const SatelliteBrightnessConfig& a,
            const SatelliteBrightnessConfig& b
        )
        {
            return
                a.solarApparentMagnitude ==
                    b.solarApparentMagnitude &&
                a.applyAtmosphericExtinction ==
                    b.applyAtmosphericExtinction &&
                a.extinctionCoefficient ==
                    b.extinctionCoefficient &&
                a.limitingMagnitude ==
                    b.limitingMagnitude &&
                a.minimumSatelliteAltitudeDeg ==
                    b.minimumSatelliteAltitudeDeg &&
                a.maximumSolarAltitudeDeg ==
                    b.maximumSolarAltitudeDeg &&
                a.requireDarkSky == b.requireDarkSky;
        }

        // 3. 연속된 밝기 충족 구간 병합
        void appendBrightInterval(
            std::vector<InterferenceTimeSpan>& intervals,
            const TimePoint& start,
            const TimePoint& end
        )
        {
            if (
                !intervals.empty() &&
                intervals.back().endTime == start
            )
            {
                intervals.back().endTime = end;
                return;
            }

            intervals.push_back({start, end});
        }

        // 4. 실제 SGP4 기반 평가 함수 생성
        Evaluator makeEvaluator(
            const SatelliteBrightnessCalculator& calculator,
            const PropagatorCatalog& propagators,
            const Observer& observer
        )
        {
            return [&calculator, &propagators, &observer](
                const SatellitePhotometricProperties& properties,
                const TimePoint& time
            )
            {
                const auto it = propagators.find(
                    properties.getNoradId()
                );

                if (it == propagators.end())
                {
                    throw std::invalid_argument(
                        "Missing SGP4 propagator for NORAD " +
                        std::to_string(properties.getNoradId())
                    );
                }

                return calculator.calculate(
                    it->second,
                    observer,
                    properties,
                    time
                );
            };
        }
    }

    // 5. 생성자
    BrightnessInterferenceAnalyzer::
        BrightnessInterferenceAnalyzer(
            const BrightnessInterferenceConfig& config
        )
        : config_(config)
    {
        config_.validate();

        // 시스템 시계보다 작은 샘플링 간격 거부
        toClockDuration(config_.samplingStepSeconds);
    }

    const BrightnessInterferenceConfig&
    BrightnessInterferenceAnalyzer::getConfig() const noexcept
    {
        return config_;
    }

    // 6. 위성 광학 특성 카탈로그 검증
    void BrightnessInterferenceAnalyzer::
        validatePhotometricCatalog(
            const PhotometricCatalog& properties
        )
    {
        for (const auto& [noradId, property] : properties)
        {
            if (
                noradId <= 0 ||
                noradId != property.getNoradId()
            )
            {
                throw std::invalid_argument(
                    "Photometric catalog NORAD ID mismatch."
                );
            }
        }
    }

    // 7. 원본 기하학적 분석 결과 검증
    void BrightnessInterferenceAnalyzer::
        validateGeometricResult(
            const ExposureInterferenceResult& result
        )
    {
        const auto& exposure = result.exposure;

        for (const auto& interval :
             result.interferenceIntervals)
        {
            if (!interval.isValid())
            {
                throw std::invalid_argument(
                    "Invalid geometric interference interval."
                );
            }

            if (
                interval.exposureId != exposure.getId() ||
                interval.targetId != exposure.getTargetId()
            )
            {
                throw std::invalid_argument(
                    "Interference interval identity mismatch."
                );
            }

            if (
                interval.getStartTime() < exposure.getStartTime() ||
                interval.getEndTime() > exposure.getEndTime()
            )
            {
                throw std::invalid_argument(
                    "Interference interval exceeds exposure."
                );
            }
        }

        // 원본 중첩 구간의 합집합 재검증
        const auto merged = Merger::merge(
            result.interferenceIntervals
        );

        if (merged.size() != result.mergedIntervals.size())
        {
            throw std::invalid_argument(
                "Inconsistent geometric merged intervals."
            );
        }

        for (std::size_t i = 0; i < merged.size(); ++i)
        {
            if (
                merged[i].startTime !=
                    result.mergedIntervals[i].startTime ||
                merged[i].endTime !=
                    result.mergedIntervals[i].endTime
            )
            {
                throw std::invalid_argument(
                    "Geometric merged interval mismatch."
                );
            }
        }
    }

    // 8. 개별 위성 중첩 구간의 밝기 분석
    BrightnessIntervalResult
    BrightnessInterferenceAnalyzer::analyzeInterval(
        const InterferenceInterval& interval,
        const PhotometricCatalog& properties,
        const Evaluator& evaluator,
        std::size_t& totalEvaluations
    ) const
    {
        BrightnessIntervalResult result;
        result.sourceInterval = interval;

        const auto propertyIt =
            properties.find(interval.noradId);

        // 8-1. 광학 특성이 없는 경우
        if (propertyIt == properties.end())
        {
            if (config_.requirePhotometricProperties)
            {
                throw std::invalid_argument(
                    "Missing photometric properties for NORAD " +
                    std::to_string(interval.noradId)
                );
            }

            // 밝기를 알 수 없는 구간으로 기록한다.
            result.unknownIntervals.push_back(interval.span);

            return result;
        }

        const auto& property = propertyIt->second;

        result.hasPhotometricProperties = true;
        result.usedUnmeasuredProperties = !property.isMeasured();

        // 8-2. 샘플링 설정
        const Duration step =
            toClockDuration(config_.samplingStepSeconds);

        TimePoint current = interval.getStartTime();
        const TimePoint end = interval.getEndTime();

        // 8-3. 중간 시각 샘플링
        //
        // 각 시간 구간의 중간 시각에서 밝기를 평가한다.
        // 해당 샘플의 판정 결과를 전체 셀에 적용한다.
        while (current < end)
        {
            if (totalEvaluations >= config_.maxEvaluations)
            {
                throw std::runtime_error(
                    "Brightness evaluation budget exceeded."
                );
            }

            const Duration remaining = end - current;

            // 마지막 구간은 남은 시간만큼 사용한다.
            const Duration cellDuration =
                std::min(step, remaining);

            const TimePoint next =
                current + cellDuration;

            const TimePoint midpoint =
                current + cellDuration / 2;

            // 실제 또는 합성 밝기 평가
            const auto sample = evaluator(
                property,
                midpoint
            );

            // 8-4. 평가 결과 일관성 검사
            if (
                sample.noradId != interval.noradId ||
                sample.timestamp != midpoint
            )
            {
                throw std::runtime_error(
                    "Brightness sample identity or time mismatch."
                );
            }

            if (
                !sameBrightnessConfig(
                    sample.config,
                    config_.brightnessConfig
                )
            )
            {
                throw std::runtime_error(
                    "Brightness sample configuration mismatch."
                );
            }

            const double illumination =
                sample.getIlluminationFraction();

            if (
                !std::isfinite(illumination) ||
                illumination < 0.0 ||
                illumination > 1.0
            )
            {
                throw std::runtime_error(
                    "Invalid sample illumination fraction."
                );
            }

            ++result.evaluations;
            ++totalEvaluations;

            const double cellSeconds =
                std::chrono::duration<double>(
                    cellDuration
                ).count();

            result.maximumSampleGapSeconds = std::max(
                result.maximumSampleGapSeconds,
                cellSeconds
            );

            // 8-5. 조명 상태 통계
            if (sample.isIlluminated())
            {
                ++result.illuminatedSamples;
            }

            if (sample.isInUmbra())
            {
                ++result.umbraSamples;
            }

            if (
                sample.status ==
                SatelliteBrightnessStatus::FainterThanThreshold
            )
            {
                ++result.faintSamples;
            }

            // 8-6. 가장 밝은 샘플 기록
            if (sample.hasFiniteApparentMagnitude())
            {
                const double magnitude =
                    sample.apparentMagnitude.value();

                if (
                    !result.brightestMagnitude.has_value() ||
                    magnitude < result.brightestMagnitude.value()
                )
                {
                    result.brightestMagnitude = magnitude;
                    result.brightestTime = midpoint;
                }
            }

            // 8-7. 모델 품질 정보 누적
            result.usedApproximateFrameTransform |=
                sample.usedApproximateFrameTransform;

            result.usedLambertianApproximation |=
                sample.usedLambertianApproximation;

            result.usedUnmeasuredProperties |=
                !sample.usesMeasuredProperties();

            // 8-8. 밝기 조건을 충족한 시간 구간 저장
            if (sample.isBrightnessCandidate())
            {
                ++result.brightSamples;

                appendBrightInterval(
                    result.brightIntervals,
                    current,
                    next
                );
            }

            current = next;
        }

        return result;
    }

    // 9. 단일 노출의 밝기 기반 방해 분석
    BrightnessInterferenceResult
    BrightnessInterferenceAnalyzer::analyze(
        const ExposureInterferenceResult& geometricResult,
        const PhotometricCatalog& properties,
        const Evaluator& evaluator
    ) const
    {
        if (!evaluator)
        {
            throw std::invalid_argument(
                "Brightness evaluator must not be empty."
            );
        }

        validatePhotometricCatalog(properties);
        validateGeometricResult(geometricResult);

        const auto startTime =
            std::chrono::steady_clock::now();

        BrightnessInterferenceResult result(geometricResult);
        result.config = config_;

        std::vector<InterferenceTimeSpan> allBrightIntervals;
        std::vector<InterferenceTimeSpan> allUnknownIntervals;

        result.intervalResults.reserve(
            geometricResult.interferenceIntervals.size()
        );

        // 9-1. 개별 위성 통과 구간 분석
        for (const auto& interval :
             geometricResult.interferenceIntervals)
        {
            auto intervalResult = analyzeInterval(
                interval,
                properties,
                evaluator,
                result.totalEvaluations
            );

            // 밝기 충족 구간 수집
            allBrightIntervals.insert(
                allBrightIntervals.end(),
                intervalResult.brightIntervals.begin(),
                intervalResult.brightIntervals.end()
            );

            // 밝기 미확인 구간 수집
            allUnknownIntervals.insert(
                allUnknownIntervals.end(),
                intervalResult.unknownIntervals.begin(),
                intervalResult.unknownIntervals.end()
            );

            result.maximumSampleGapSeconds = std::max(
                result.maximumSampleGapSeconds,
                intervalResult.maximumSampleGapSeconds
            );

            result.intervalResults.push_back(
                std::move(intervalResult)
            );
        }

        // 9-2. 여러 위성의 중첩 시간 중복 제거
        result.mergedBrightIntervals =
            Merger::merge(allBrightIntervals);

        result.mergedUnknownIntervals =
            Merger::merge(allUnknownIntervals);

        // 9-3. 결과 불변 조건 확인
        const double geometricDuration =
            result.getGeometricOverlapSeconds();

        const double tolerance =
            1.0e-9 * std::max(1.0, geometricDuration);

        if (
            result.getBrightOverlapSeconds() >
                geometricDuration + tolerance ||
            result.getUnknownOverlapSeconds() >
                geometricDuration + tolerance
        )
        {
            throw std::logic_error(
                "Brightness overlap exceeds geometric overlap."
            );
        }

        // 9-4. 실행 시간 기록
        const auto endTime =
            std::chrono::steady_clock::now();

        result.executionMilliseconds =
            std::chrono::duration<double, std::milli>(
                endTime - startTime
            ).count();

        return result;
    }

    // 10. 전체 관측 세션의 밝기 기반 방해 분석
    SessionBrightnessInterferenceResult
    BrightnessInterferenceAnalyzer::analyze(
        const SessionInterferenceResult& geometricResult,
        const PhotometricCatalog& properties,
        const Evaluator& evaluator
    ) const
    {
        if (!evaluator)
        {
            throw std::invalid_argument(
                "Brightness evaluator must not be empty."
            );
        }

        validatePhotometricCatalog(properties);

        const auto startTime =
            std::chrono::steady_clock::now();

        SessionBrightnessInterferenceResult result;

        result.sessionId = geometricResult.sessionId;
        result.sessionName = geometricResult.sessionName;

        result.exposureResults.reserve(
            geometricResult.exposureResults.size()
        );

        std::optional<TimePoint> previousEnd;

        for (const auto& exposureResult :
             geometricResult.exposureResults)
        {
            // 세션 내 노출 구간은 정렬되어 있어야 하며
            // 서로 중첩될 수 없다.
            if (
                previousEnd.has_value() &&
                exposureResult.exposure.getStartTime() <
                    previousEnd.value()
            )
            {
                throw std::invalid_argument(
                    "Session exposures overlap or are unordered."
                );
            }

            auto brightnessResult = analyze(
                exposureResult,
                properties,
                evaluator
            );

            // 전체 평가 횟수 오버플로 검사
            if (
                brightnessResult.totalEvaluations >
                std::numeric_limits<std::size_t>::max() -
                    result.totalEvaluations
            )
            {
                throw std::overflow_error(
                    "Session evaluation count overflow."
                );
            }

            result.totalEvaluations +=
                brightnessResult.totalEvaluations;

            result.exposureResults.push_back(
                std::move(brightnessResult)
            );

            previousEnd =
                exposureResult.exposure.getEndTime();
        }

        const auto endTime =
            std::chrono::steady_clock::now();

        result.executionMilliseconds =
            std::chrono::duration<double, std::milli>(
                endTime - startTime
            ).count();

        return result;
    }

    // 11. 실제 SGP4 기반 단일 노출 분석
    BrightnessInterferenceResult
    BrightnessInterferenceAnalyzer::analyze(
        const ExposureInterferenceResult& geometricResult,
        const PhotometricCatalog& properties,
        const PropagatorCatalog& propagators,
        const Observer& observer
    ) const
    {
        const SatelliteBrightnessCalculator calculator(
            config_.brightnessConfig
        );

        return analyze(
            geometricResult,
            properties,
            makeEvaluator(calculator, propagators, observer)
        );
    }

    // 12. 실제 SGP4 기반 전체 세션 분석
    SessionBrightnessInterferenceResult
    BrightnessInterferenceAnalyzer::analyze(
        const SessionInterferenceResult& geometricResult,
        const PhotometricCatalog& properties,
        const PropagatorCatalog& propagators,
        const Observer& observer
    ) const
    {
        const SatelliteBrightnessCalculator calculator(
            config_.brightnessConfig
        );

        return analyze(
            geometricResult,
            properties,
            makeEvaluator(calculator, propagators, observer)
        );
    }
}