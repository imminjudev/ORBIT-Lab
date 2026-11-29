#pragma once

#include <cstddef>
#include <vector>

#include "astronomy/ExposureInterval.hpp"
#include "astronomy/ObservationSession.hpp"
#include "astronomy/InterferenceInterval.hpp"
#include "astronomy/ExposureInterferenceResult.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"

namespace orbit
{
    // 위성 통과 구간과 망원경 노출 구간의
    // 기하학적 시간 중첩을 분석한다.
    class ExposureInterferenceAnalyzer
    {
    private:
        static void validateExpectedSatellites(
            const std::vector<int>& expectedSatelliteIds
        );

        static void validateSourceAnalysis(
            const FOVCrossingAnalysisResult& analysis
        );

        static void validateInputs(
            const std::vector<FOVCrossingAnalysisResult>& analyses,
            const std::vector<int>& expectedSatelliteIds
        );

        // 해당 이벤트가 불연속 의심 이벤트인지 확인
        static bool isSuspectedDiscontinuity(
            const FOVCrossingAnalysisResult& analysis,
            std::size_t eventIndex
        );

        // 위성별 분석 범위 생성
        static ExposureAnalysisCoverage createCoverage(
            const ExposureInterval& exposure,
            int noradId,
            const FOVCrossingAnalysisResult* analysis,
            std::size_t analysisIndex
        );

        // 개별 위성 통과와 노출 중첩 구간 생성
        static InterferenceInterval createInterference(
            const ExposureInterval& exposure,
            const FOVCrossingAnalysisResult& analysis,
            std::size_t analysisIndex,
            std::size_t eventIndex
        );

        // 입력 검증이 완료된 상태에서 단일 노출 분석
        static ExposureInterferenceResult analyzeValidated(
            const ExposureInterval& exposure,
            const std::vector<FOVCrossingAnalysisResult>& analyses,
            const std::vector<int>& expectedSatelliteIds
        );

    public:
        ExposureInterferenceAnalyzer() = default;

        // ====================================
        // 1. 단일 노출 분석
        // ====================================

        ExposureInterferenceResult analyze(
            const ExposureInterval& exposure,
            const std::vector<FOVCrossingAnalysisResult>& analyses,
            const std::vector<int>& expectedSatelliteIds
        ) const;

        // ====================================
        // 2. 전체 관측 세션 분석
        // ====================================

        SessionInterferenceResult analyze(
            const ObservationSession& session,
            const std::vector<FOVCrossingAnalysisResult>& analyses,
            const std::vector<int>& expectedSatelliteIds
        ) const;

        // ====================================
        // 3. 방해 후보 미검출 시간 구간
        // ====================================

        // 분석 범위가 불완전한 경우에도
        // 미검출 시간 구간을 반환할 수 있다.
        //
        // 안전한 촬영 시간임을 보장하지 않는다.
        std::vector<InterferenceTimeSpan>
        findUnobstructedIntervals(
            const ExposureInterferenceResult& result
        ) const;
    };
}