#pragma once

#include <vector>

#include "astronomy/AstronomyInterferenceReport.hpp"

namespace orbit
{
    // 위성별 천문 관측 방해 통계 계산기
    class AstronomySatelliteStatisticsCalculator
    {
    public:
        static std::vector<AstronomySatelliteStatistics>
        calculate(
            const std::vector<int>& expectedSatelliteIds,
            const std::vector<FOVCrossingAnalysisResult>& crossingAnalyses,
            const AstronomyReportSession& session
        );

        // 기하학적 방해 시간 기준 내림차순 정렬
        static void sortByGeometricInterference(
            std::vector<AstronomySatelliteStatistics>& statistics
        );

        // 밝기 기반 방해 시간 기준 내림차순 정렬
        static void sortByBrightInterference(
            std::vector<AstronomySatelliteStatistics>& statistics
        );
    };
}