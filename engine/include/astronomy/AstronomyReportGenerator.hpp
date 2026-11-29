#pragma once

#include "astronomy/AstronomyInterferenceReport.hpp"
#include "astronomy/AstronomySatelliteStatisticsCalculator.hpp"
#include "astronomy/ObservationScheduleOptimizer.hpp"

namespace orbit
{
    // 통합 천문 관측 방해 보고서 생성기
    class AstronomyReportGenerator
    {
    public:
        using PhotometricCatalog =
            BrightnessInterferenceAnalyzer::PhotometricCatalog;

        using PropagatorCatalog =
            BrightnessInterferenceAnalyzer::PropagatorCatalog;

    private:
        AstronomyReportConfig config_;

        AstronomyReportSession analyzeSession(
            const AstronomyInterferenceReport& report,
            const ObservationScheduleCandidate& candidate,
            const PropagatorCatalog& propagators,
            const PhotometricCatalog& properties
        ) const;

        static void collectQualityWarnings(
            AstronomyInterferenceReport& report
        );

    public:
        explicit AstronomyReportGenerator(
            const AstronomyReportConfig& config = {}
        );

        const AstronomyReportConfig&
        getConfig() const noexcept;

        // 위성 궤도 데이터 기반 통합 보고서 생성
        AstronomyInterferenceReport generate(
            const ObservationOptimizationRequest& request,
            const AstronomicalTarget& target,
            const Observer& observer,
            const FieldOfView& fieldOfView,
            const PropagatorCatalog& propagators,
            const PhotometricCatalog& properties,
            const AstronomyReportSource& source = {}
        ) const;
    };
}