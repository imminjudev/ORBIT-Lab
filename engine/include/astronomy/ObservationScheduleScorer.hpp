#pragma once

#include "astronomy/ObservationOptimizationConfig.hpp"
#include "astronomy/ObservationOptimizationRequest.hpp"
#include "astronomy/ObservationScheduleCandidate.hpp"

namespace orbit
{
    // 관측 스케줄 목적 함수 및 제약 조건 평가
    class ObservationScheduleScorer
    {
    private:
        ObservationOptimizationConfig config_;

        static void validateCandidate(
            const ObservationScheduleCandidate& candidate,
            const ObservationOptimizationRequest& request
        );

        ObservationCandidateStatus classify(
            const ObservationScheduleCandidate& candidate
        ) const noexcept;

        double calculateObjectiveCost(
            const ObservationScheduleCandidate& candidate
        ) const;

    public:
        explicit ObservationScheduleScorer(
            const ObservationOptimizationConfig& config = {}
        );

        const ObservationOptimizationConfig&
        getConfig() const noexcept;

        // 후보의 패널티, 상태 및 목적 함수 계산
        void score(
            ObservationScheduleCandidate& candidate,
            const ObservationOptimizationRequest& request
        ) const;

        // 후보 상태 문자열 변환
        static const char* statusToString(
            ObservationCandidateStatus status
        ) noexcept;

        // 최적화 목적 함수 문자열 변환
        static const char* objectiveToString(
            ObservationOptimizationObjective objective
        ) noexcept;
    };
}