#pragma once

#include <vector>

#include "astronomy/ObservationOptimizationResult.hpp"
#include "astronomy/ObservationVisibilityAnalyzer.hpp"
#include "astronomy/ObservationScheduleScorer.hpp"
#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/BrightnessInterferenceAnalyzer.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"

namespace orbit
{
    class ObservationScheduleOptimizer
    {
    public:
        using TimePoint = TimeUtils::TimePoint;

        using VisibilityEvaluator =
            ObservationVisibilityAnalyzer::Evaluator;

        using BrightnessEvaluator =
            BrightnessInterferenceAnalyzer::Evaluator;

        using PhotometricCatalog =
            BrightnessInterferenceAnalyzer::PhotometricCatalog;

        using PropagatorCatalog =
            BrightnessInterferenceAnalyzer::PropagatorCatalog;

    private:
        ObservationOptimizationConfig config_;

        ObservationScheduleScorer scorer_;

        ObservationScheduleCandidate evaluateCandidate(
            const ObservationOptimizationRequest& request,
            const TimePoint& start,
            std::size_t index,
            const std::vector<FOVCrossingAnalysisResult>& analyses,
            const std::vector<int>& expectedSatelliteIds,
            const PhotometricCatalog& properties,
            const VisibilityEvaluator& visibilityEvaluator,
            const BrightnessEvaluator& brightnessEvaluator,
            std::size_t remainingVisibilityEvaluations
        ) const;

        static void rankCandidates(
            ObservationOptimizationResult& result
        );

    public:
        explicit ObservationScheduleOptimizer(
            const ObservationOptimizationConfig& config = {}
        );

        const ObservationOptimizationConfig&
        getConfig() const noexcept;

        // 합성 데이터 및 기존 FOV 분석 결과 기반 최적화
        ObservationOptimizationResult optimize(
            const ObservationOptimizationRequest& request,
            const std::vector<FOVCrossingAnalysisResult>& analyses,
            const std::vector<int>& expectedSatelliteIds,
            const PhotometricCatalog& properties,
            const VisibilityEvaluator& visibilityEvaluator,
            const BrightnessEvaluator& brightnessEvaluator = {}
        ) const;

        // 실제 SGP4 위성 데이터 기반 최적화
        ObservationOptimizationResult optimize(
            const ObservationOptimizationRequest& request,
            const AstronomicalTarget& target,
            const Observer& observer,
            const FieldOfView& fieldOfView,
            const PropagatorCatalog& propagators,
            const PhotometricCatalog& properties
        ) const;

        static const char* strategyToString(
            ObservationOptimizationStrategy strategy
        ) noexcept;
    };
}