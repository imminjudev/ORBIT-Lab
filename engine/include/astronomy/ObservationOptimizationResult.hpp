#pragma once

#include <vector>
#include <string>
#include <optional>
#include <cstddef>

#include "astronomy/ObservationOptimizationConfig.hpp"
#include "astronomy/ObservationOptimizationRequest.hpp"
#include "astronomy/ObservationScheduleCandidate.hpp"

namespace orbit
{
    struct ObservationOptimizationResult
    {
        // 1. 최적화 설정 및 관측 대상
        ObservationOptimizationConfig config;

        std::string targetId;

        TimeUtils::TimePoint searchStartTime{};
        TimeUtils::TimePoint searchEndTime{};

        // 2. 평가된 후보 목록
        // 후보는 평가 순서대로 저장한다.
        std::vector<ObservationScheduleCandidate> candidates;

        // candidates 벡터 내부 인덱스
        std::optional<std::size_t> baselineCandidateIndex;
        std::optional<std::size_t> bestCandidateIndex;

        // 3. 탐색 통계
        std::size_t totalSearchPositions{0};

        std::size_t totalVisibilityEvaluations{0};
        std::size_t totalBrightnessEvaluations{0};
        std::size_t totalCrossingEvaluations{0};

        double crossingAnalysisMilliseconds{0.0};
        double optimizationMilliseconds{0.0};
        double executionMilliseconds{0.0};

        // 모든 탐색 격자를 평가했는지 여부
        bool searchCompleted{false};

        bool candidateLimitReached{false};

        bool stoppedEarly{false};

        // 4. 생성자
        ObservationOptimizationResult(
            const ObservationOptimizationRequest& request,
            const ObservationOptimizationConfig& configuration
        );

        // 5. 후보 조회
        const ObservationScheduleCandidate*
        getBaselineCandidate() const noexcept;

        const ObservationScheduleCandidate*
        getBestCandidate() const noexcept;

        std::vector<ObservationScheduleCandidate>
        getRankedCandidates() const;

        // 6. 후보 통계
        std::size_t getCandidateCount() const noexcept;

        std::size_t getEligibleCandidateCount() const noexcept;

        std::size_t getRejectedCandidateCount() const noexcept;

        std::size_t getStatusCount(
            ObservationCandidateStatus status
        ) const noexcept;

        double getEligibleCandidateRatio() const noexcept;

        double getSearchCompletionRatio() const noexcept;

        // 7. 최적화 상태
        bool hasSolution() const noexcept;

        bool hasEligibleBaseline() const noexcept;

        bool hasImprovement() const noexcept;

        bool isExhaustiveSearchCompleted() const noexcept;

        bool hasQualityWarnings() const noexcept;

        // 8. 최적화 전후 비교
        // 양수: 감소 또는 개선
        // 음수: 증가 또는 악화
        // nullopt: 비교 불가능
        std::optional<double>
        getObjectiveCostReduction() const noexcept;

        std::optional<double>
        getObjectiveImprovementPercentage() const noexcept;

        std::optional<double>
        getGeometricOverlapReductionSeconds() const noexcept;

        std::optional<double>
        getBrightOverlapReductionSeconds() const noexcept;

        std::optional<double>
        getGeometricReductionPercentage() const noexcept;

        std::optional<double>
        getBrightReductionPercentage() const noexcept;

        std::optional<double>
        getTargetAltitudeImprovementDeg() const noexcept;

        std::optional<double>
        getRecommendedDelaySeconds() const noexcept;

        // 9. 추천 관측 세션 생성
        std::optional<ObservationSession>
        createRecommendedSession(
            const ObservationOptimizationRequest& request
        ) const;

    private:
        static std::optional<double>
        calculateReductionPercentage(
            double baseline,
            double optimized
        ) noexcept;
    };
}