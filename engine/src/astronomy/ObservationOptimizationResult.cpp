#include "astronomy/ObservationOptimizationResult.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace orbit
{
    // 1. 생성자
    ObservationOptimizationResult::
        ObservationOptimizationResult(
            const ObservationOptimizationRequest& request,
            const ObservationOptimizationConfig& configuration
        )
        : config(configuration),
          targetId(request.getTargetId()),
          searchStartTime(request.getEarliestStartTime()),
          searchEndTime(request.getLatestEndTime())
    {
        config.validate();
    }

    // 2. 기준 후보 조회
    const ObservationScheduleCandidate*
    ObservationOptimizationResult::
        getBaselineCandidate() const noexcept
    {
        if (!baselineCandidateIndex ||
            *baselineCandidateIndex >= candidates.size())
        {
            return nullptr;
        }

        return &candidates[*baselineCandidateIndex];
    }

    // 3. 최적 후보 조회
    const ObservationScheduleCandidate*
    ObservationOptimizationResult::
        getBestCandidate() const noexcept
    {
        if (!bestCandidateIndex ||
            *bestCandidateIndex >= candidates.size())
        {
            return nullptr;
        }

        const auto& candidate =
            candidates[*bestCandidateIndex];

        if (!candidate.isEligible() ||
            !candidate.hasFiniteCost())
        {
            return nullptr;
        }

        return &candidate;
    }

    // 4. 순위별 후보 목록 반환
    std::vector<ObservationScheduleCandidate>
    ObservationOptimizationResult::
        getRankedCandidates() const
    {
        std::vector<ObservationScheduleCandidate> ranked;

        ranked.reserve(candidates.size());

        for (const auto& candidate : candidates)
        {
            if (candidate.isEligible() &&
                candidate.hasFiniteCost() &&
                candidate.rank > 0)
            {
                ranked.push_back(candidate);
            }
        }

        std::sort(
            ranked.begin(),
            ranked.end(),
            [](const auto& a, const auto& b)
            {
                if (a.rank != b.rank)
                {
                    return a.rank < b.rank;
                }

                return a.candidateIndex < b.candidateIndex;
            }
        );

        return ranked;
    }

    // 5. 후보 수
    std::size_t ObservationOptimizationResult::
        getCandidateCount() const noexcept
    {
        return candidates.size();
    }

    std::size_t ObservationOptimizationResult::
        getEligibleCandidateCount() const noexcept
    {
        return getStatusCount(
            ObservationCandidateStatus::Eligible
        );
    }

    std::size_t ObservationOptimizationResult::
        getRejectedCandidateCount() const noexcept
    {
        return getCandidateCount() -
            getEligibleCandidateCount() -
            getStatusCount(
                ObservationCandidateStatus::NotEvaluated
            );
    }

    std::size_t ObservationOptimizationResult::
        getStatusCount(
            ObservationCandidateStatus status
        ) const noexcept
    {
        std::size_t count = 0;

        for (const auto& candidate : candidates)
        {
            if (candidate.status == status)
            {
                ++count;
            }
        }

        return count;
    }

    // 6. 관측 가능 후보 비율
    double ObservationOptimizationResult::
        getEligibleCandidateRatio() const noexcept
    {
        const std::size_t evaluated =
            getCandidateCount() -
            getStatusCount(
                ObservationCandidateStatus::NotEvaluated
            );

        if (evaluated == 0)
        {
            return 0.0;
        }

        return
            static_cast<double>(
                getEligibleCandidateCount()
            ) /
            static_cast<double>(evaluated);
    }

    // 7. 탐색 진행률
    double ObservationOptimizationResult::
        getSearchCompletionRatio() const noexcept
    {
        if (totalSearchPositions == 0)
        {
            return 0.0;
        }

        const std::size_t evaluated =
            getCandidateCount() -
            getStatusCount(
                ObservationCandidateStatus::NotEvaluated
            );

        return std::clamp(
            static_cast<double>(evaluated) /
                static_cast<double>(totalSearchPositions),
            0.0,
            1.0
        );
    }

    // 8. 최적화 성공 여부
    bool ObservationOptimizationResult::
        hasSolution() const noexcept
    {
        return getBestCandidate() != nullptr;
    }

    bool ObservationOptimizationResult::
        hasEligibleBaseline() const noexcept
    {
        const auto* baseline = getBaselineCandidate();

        return baseline != nullptr &&
            baseline->isEligible() &&
            baseline->hasFiniteCost();
    }

    bool ObservationOptimizationResult::
        hasImprovement() const noexcept
    {
        if (!hasSolution())
        {
            return false;
        }

        // 기준 스케줄이 평가되었지만 부적격인 경우
        // 적격 스케줄을 발견한 것 자체가 개선이다.
        const auto* baseline = getBaselineCandidate();

        if (baseline == nullptr ||
            !baseline->isEvaluated())
        {
            return false;
        }

        if (!baseline->isEligible())
        {
            return true;
        }

        const auto reduction =
            getObjectiveCostReduction();

        return reduction.has_value() &&
            *reduction > config.scoreTolerance;
    }

    // 9. 전체 탐색 완료 여부
    bool ObservationOptimizationResult::
        isExhaustiveSearchCompleted() const noexcept
    {
        return
            config.strategy ==
                ObservationOptimizationStrategy::ExhaustiveSearch &&
            searchCompleted &&
            !candidateLimitReached &&
            !stoppedEarly &&
            totalSearchPositions > 0 &&
            getCandidateCount() == totalSearchPositions &&
            getStatusCount(
                ObservationCandidateStatus::NotEvaluated
            ) == 0;
    }

    // 10. 품질 경고
    bool ObservationOptimizationResult::
        hasQualityWarnings() const noexcept
    {
        if (!searchCompleted ||
            candidateLimitReached ||
            stoppedEarly ||
            !hasSolution())
        {
            return true;
        }

        const auto* baseline = getBaselineCandidate();
        const auto* best = getBestCandidate();

        return
            baseline == nullptr ||
            baseline->hasQualityWarnings() ||
            best->hasQualityWarnings();
    }

    // 11. 목적 함수 비용 감소량
    std::optional<double>
    ObservationOptimizationResult::
        getObjectiveCostReduction() const noexcept
    {
        const auto* baseline = getBaselineCandidate();
        const auto* best = getBestCandidate();

        if (!hasEligibleBaseline() || best == nullptr)
        {
            return std::nullopt;
        }

        return baseline->objectiveCost -
            best->objectiveCost;
    }

    // 12. 공통 감소율 계산
    std::optional<double>
    ObservationOptimizationResult::
        calculateReductionPercentage(
            double baseline,
            double optimized
        ) noexcept
    {
        if (!std::isfinite(baseline) ||
            !std::isfinite(optimized) ||
            baseline <= 0.0 ||
            optimized < 0.0)
        {
            return std::nullopt;
        }

        const double percentage =
            (baseline - optimized) /
                baseline * 100.0;

        if (!std::isfinite(percentage))
        {
            return std::nullopt;
        }

        return percentage;
    }

    // 13. 목적 함수 개선율
    std::optional<double>
    ObservationOptimizationResult::
        getObjectiveImprovementPercentage() const noexcept
    {
        const auto* baseline = getBaselineCandidate();
        const auto* best = getBestCandidate();

        if (!hasEligibleBaseline() || best == nullptr)
        {
            return std::nullopt;
        }

        return calculateReductionPercentage(
            baseline->objectiveCost,
            best->objectiveCost
        );
    }

    // 14. 기하학적 중첩 감소 시간
    std::optional<double>
    ObservationOptimizationResult::
        getGeometricOverlapReductionSeconds() const noexcept
    {
        const auto* baseline = getBaselineCandidate();
        const auto* best = getBestCandidate();

        if (baseline == nullptr || best == nullptr ||
            !baseline->geometricAnalysisPerformed ||
            !best->geometricAnalysisPerformed ||
            !baseline->geometricCoverageComplete ||
            !best->geometricCoverageComplete)
        {
            return std::nullopt;
        }

        return baseline->geometricOverlapSeconds -
            best->geometricOverlapSeconds;
    }

    // 15. 밝기 기반 중첩 감소 시간
    std::optional<double>
    ObservationOptimizationResult::
        getBrightOverlapReductionSeconds() const noexcept
    {
        const auto* baseline = getBaselineCandidate();
        const auto* best = getBestCandidate();

        if (baseline == nullptr || best == nullptr ||
            !baseline->brightnessAnalysisPerformed ||
            !best->brightnessAnalysisPerformed ||
            !baseline->hasCompleteCoverage() ||
            !best->hasCompleteCoverage())
        {
            return std::nullopt;
        }

        return baseline->brightOverlapSeconds -
            best->brightOverlapSeconds;
    }

    // 16. 기하학적 중첩 감소율
    std::optional<double>
    ObservationOptimizationResult::
        getGeometricReductionPercentage() const noexcept
    {
        if (!getGeometricOverlapReductionSeconds())
        {
            return std::nullopt;
        }

        return calculateReductionPercentage(
            getBaselineCandidate()->geometricOverlapSeconds,
            getBestCandidate()->geometricOverlapSeconds
        );
    }

    // 17. 밝기 기반 중첩 감소율
    std::optional<double>
    ObservationOptimizationResult::
        getBrightReductionPercentage() const noexcept
    {
        if (!getBrightOverlapReductionSeconds())
        {
            return std::nullopt;
        }

        return calculateReductionPercentage(
            getBaselineCandidate()->brightOverlapSeconds,
            getBestCandidate()->brightOverlapSeconds
        );
    }

    // 18. 평균 천체 고도 개선량
    std::optional<double>
    ObservationOptimizationResult::
        getTargetAltitudeImprovementDeg() const noexcept
    {
        const auto* baseline = getBaselineCandidate();
        const auto* best = getBestCandidate();

        if (baseline == nullptr || best == nullptr ||
            baseline->visibilityEvaluations == 0 ||
            best->visibilityEvaluations == 0)
        {
            return std::nullopt;
        }

        return best->averageTargetAltitudeDeg -
            baseline->averageTargetAltitudeDeg;
    }

    // 19. 추천 관측 시작 지연 시간
    std::optional<double>
    ObservationOptimizationResult::
        getRecommendedDelaySeconds() const noexcept
    {
        const auto* best = getBestCandidate();

        if (best == nullptr)
        {
            return std::nullopt;
        }

        return best->delaySeconds;
    }

    // 20. 최적화된 관측 세션 생성
    std::optional<ObservationSession>
    ObservationOptimizationResult::
        createRecommendedSession(
            const ObservationOptimizationRequest& request
        ) const
    {
        if (request.getTargetId() != targetId ||
            request.getEarliestStartTime() != searchStartTime ||
            request.getLatestEndTime() != searchEndTime)
        {
            throw std::invalid_argument(
                "Optimization request mismatch."
            );
        }

        const auto* best = getBestCandidate();

        if (best == nullptr)
        {
            return std::nullopt;
        }

        auto session = request.createSession(
            best->startTime
        );

        if (session.getEndTime() != best->endTime ||
            session.size() != best->exposureCount ||
            session.getTotalExposureSeconds() !=
                best->totalExposureSeconds ||
            session.getDurationSeconds() !=
                best->sessionDurationSeconds)
        {
            throw std::logic_error(
                "Recommended session configuration mismatch."
            );
        }

        return session;
    }
}