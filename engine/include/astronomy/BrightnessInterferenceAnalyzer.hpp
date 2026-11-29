#pragma once

#include <functional>
#include <unordered_map>

#include "astronomy/BrightnessInterferenceConfig.hpp"
#include "astronomy/BrightnessInterferenceResult.hpp"
#include "astronomy/SatelliteBrightnessCalculator.hpp"

namespace orbit
{
    class BrightnessInterferenceAnalyzer
    {
    public:
        using TimePoint = TimeUtils::TimePoint;

        using PhotometricCatalog =
            std::unordered_map<int, SatellitePhotometricProperties>;

        using PropagatorCatalog =
            std::unordered_map<int, SGP4Propagator>;

        // 합성 데이터 및 실제 위성 밝기 평가에 사용
        using Evaluator = std::function<SatelliteBrightnessResult(
            const SatellitePhotometricProperties&,
            const TimePoint&
        )>;

    private:
        BrightnessInterferenceConfig config_;

        // 개별 기하학적 중첩 구간의 밝기 분석
        BrightnessIntervalResult analyzeInterval(
            const InterferenceInterval& interval,
            const PhotometricCatalog& properties,
            const Evaluator& evaluator,
            std::size_t& totalEvaluations
        ) const;

        static void validatePhotometricCatalog(
            const PhotometricCatalog& properties
        );

        static void validateGeometricResult(
            const ExposureInterferenceResult& result
        );

    public:
        explicit BrightnessInterferenceAnalyzer(
            const BrightnessInterferenceConfig& config = {}
        );

        const BrightnessInterferenceConfig&
        getConfig() const noexcept;

        // 1. 평가 함수 기반 단일 노출 분석
        BrightnessInterferenceResult analyze(
            const ExposureInterferenceResult& geometricResult,
            const PhotometricCatalog& properties,
            const Evaluator& evaluator
        ) const;

        // 2. 평가 함수 기반 전체 세션 분석
        SessionBrightnessInterferenceResult analyze(
            const SessionInterferenceResult& geometricResult,
            const PhotometricCatalog& properties,
            const Evaluator& evaluator
        ) const;

        // 3. 실제 SGP4 기반 단일 노출 분석
        BrightnessInterferenceResult analyze(
            const ExposureInterferenceResult& geometricResult,
            const PhotometricCatalog& properties,
            const PropagatorCatalog& propagators,
            const Observer& observer
        ) const;

        // 4. 실제 SGP4 기반 전체 세션 분석
        SessionBrightnessInterferenceResult analyze(
            const SessionInterferenceResult& geometricResult,
            const PhotometricCatalog& properties,
            const PropagatorCatalog& propagators,
            const Observer& observer
        ) const;
    };
}