#include "astronomy/ObservationScheduleScorer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        constexpr double EPSILON = 1.0e-9;

        bool nearlyEqual(double a, double b)
        {
            return std::abs(a - b) <=
                EPSILON * std::max({
                    1.0, std::abs(a), std::abs(b)
                });
        }

        void validateAltitude(double altitude)
        {
            if (!std::isfinite(altitude) ||
                altitude < -90.0 ||
                altitude > 90.0)
            {
                throw std::invalid_argument(
                    "Invalid candidate altitude."
                );
            }
        }

        void validateOverlap(
            double overlap,
            double exposureSeconds
        )
        {
            const double tolerance =
                EPSILON * std::max(1.0, exposureSeconds);

            if (!std::isfinite(overlap) ||
                overlap < 0.0 ||
                overlap > exposureSeconds + tolerance)
            {
                throw std::invalid_argument(
                    "Invalid candidate overlap duration."
                );
            }
        }
    }

    // 1. 생성자
    ObservationScheduleScorer::ObservationScheduleScorer(
        const ObservationOptimizationConfig& config
    )
        : config_(config)
    {
        config_.validate();
    }

    const ObservationOptimizationConfig&
    ObservationScheduleScorer::getConfig() const noexcept
    {
        return config_;
    }

    // 2. 후보 스케줄 유효성 검사
    void ObservationScheduleScorer::validateCandidate(
        const ObservationScheduleCandidate& candidate,
        const ObservationOptimizationRequest& request
    )
    {
        // 2-1. 관측 시간 범위 확인
        if (!request.canStartAt(candidate.startTime) ||
            candidate.endTime <= candidate.startTime ||
            candidate.endTime > request.getLatestEndTime())
        {
            throw std::invalid_argument(
                "Candidate is outside the search window."
            );
        }

        const auto actualDuration =
            candidate.endTime - candidate.startTime;

        const auto& baseline =
            request.getBaselineSession();

        const auto requiredDuration =
            baseline.getEndTime() - baseline.getStartTime();

        if (actualDuration != requiredDuration)
        {
            throw std::invalid_argument(
                "Candidate session duration mismatch."
            );
        }

        const double actualDelay =
            std::chrono::duration<double>(
                candidate.startTime -
                request.getEarliestStartTime()
            ).count();

        if (!std::isfinite(candidate.delaySeconds) ||
            candidate.delaySeconds < 0.0 ||
            !nearlyEqual(
                candidate.delaySeconds,
                actualDelay
            ))
        {
            throw std::invalid_argument(
                "Candidate delay mismatch."
            );
        }

        // 2-2. 노출 시간 및 횟수 검사
        if (
            !std::isfinite(candidate.totalExposureSeconds) ||
            !std::isfinite(candidate.sessionDurationSeconds) ||
            candidate.totalExposureSeconds <= 0.0 ||
            candidate.exposureCount != request.getExposureCount() ||
            !nearlyEqual(
                candidate.totalExposureSeconds,
                request.getTotalExposureSeconds()
            ) ||
            !nearlyEqual(
                candidate.sessionDurationSeconds,
                request.getRequiredSessionSeconds()
            )
        )
        {
            throw std::invalid_argument(
                "Candidate exposure configuration mismatch."
            );
        }

        // 2-3. 관측 환경 검사
        if (candidate.visibilityEvaluations == 0)
        {
            throw std::invalid_argument(
                "Candidate has no visibility evaluations."
            );
        }

        validateAltitude(candidate.minimumTargetAltitudeDeg);
        validateAltitude(candidate.maximumTargetAltitudeDeg);
        validateAltitude(candidate.averageTargetAltitudeDeg);
        validateAltitude(candidate.minimumSolarAltitudeDeg);
        validateAltitude(candidate.maximumSolarAltitudeDeg);

        if (
            candidate.minimumTargetAltitudeDeg >
                candidate.maximumTargetAltitudeDeg ||
            candidate.averageTargetAltitudeDeg <
                candidate.minimumTargetAltitudeDeg - EPSILON ||
            candidate.averageTargetAltitudeDeg >
                candidate.maximumTargetAltitudeDeg + EPSILON ||
            candidate.minimumSolarAltitudeDeg >
                candidate.maximumSolarAltitudeDeg
        )
        {
            throw std::invalid_argument(
                "Inconsistent candidate altitude statistics."
            );
        }

        // 2-4. 위성 방해 시간 검사
        validateOverlap(
            candidate.geometricOverlapSeconds,
            candidate.totalExposureSeconds
        );

        validateOverlap(
            candidate.brightOverlapSeconds,
            candidate.totalExposureSeconds
        );

        validateOverlap(
            candidate.unknownOverlapSeconds,
            candidate.totalExposureSeconds
        );

        const double tolerance =
            EPSILON *
            std::max(1.0, candidate.totalExposureSeconds);

        if (
            candidate.brightOverlapSeconds >
                candidate.geometricOverlapSeconds + tolerance ||
            candidate.unknownOverlapSeconds >
                candidate.geometricOverlapSeconds + tolerance
        )
        {
            throw std::invalid_argument(
                "Photometric overlap exceeds geometric overlap."
            );
        }

        // 2-5. 방해받은 노출 횟수 검사
        if (
            candidate.geometricAffectedExposureCount >
                candidate.exposureCount ||
            candidate.brightAffectedExposureCount >
                candidate.geometricAffectedExposureCount
        )
        {
            throw std::invalid_argument(
                "Invalid affected exposure count."
            );
        }

        // 2-6. 미수행 분석 결과 검사
        if (
            !candidate.geometricAnalysisPerformed &&
            (
                candidate.geometricCoverageComplete ||
                candidate.geometricOverlapSeconds != 0.0 ||
                candidate.geometricAffectedExposureCount != 0 ||
                candidate.brightnessAnalysisPerformed
            )
        )
        {
            throw std::invalid_argument(
                "Inconsistent geometric analysis state."
            );
        }

        if (
            !candidate.brightnessAnalysisPerformed &&
            (
                candidate.brightnessCoverageComplete ||
                candidate.brightOverlapSeconds != 0.0 ||
                candidate.unknownOverlapSeconds != 0.0 ||
                candidate.brightAffectedExposureCount != 0 ||
                candidate.brightnessEvaluations != 0 ||
                candidate.brightestMagnitude.has_value()
            )
        )
        {
            throw std::invalid_argument(
                "Inconsistent brightness analysis state."
            );
        }

        if (
            candidate.brightestMagnitude.has_value() &&
            !std::isfinite(candidate.brightestMagnitude.value())
        )
        {
            throw std::invalid_argument(
                "Invalid brightest magnitude."
            );
        }
    }

    // 3. 관측 후보 제약 조건 판정
    ObservationCandidateStatus
    ObservationScheduleScorer::classify(
        const ObservationScheduleCandidate& candidate
    ) const noexcept
    {
        using Status = ObservationCandidateStatus;

        if (!candidate.targetVisibilitySatisfied)
        {
            return Status::TargetBelowMinimumAltitude;
        }

        if (config_.requireDarkSky &&
            !candidate.darkSkySatisfied)
        {
            return Status::SkyTooBright;
        }

        // 필요한 분석이 수행되지 않은 경우
        if (
            !candidate.geometricAnalysisPerformed ||
            (
                config_.usesBrightnessAnalysis() &&
                !candidate.brightnessAnalysisPerformed
            )
        )
        {
            return Status::IncompleteCoverage;
        }

        if (
            config_.requireCompleteCoverage &&
            !candidate.hasCompleteCoverage()
        )
        {
            return Status::IncompleteCoverage;
        }

        if (
            candidate.getGeometricInterferenceRatio() >
                config_.maximumGeometricInterferenceRatio
        )
        {
            return Status::ExcessiveGeometricInterference;
        }

        // 밝기 분석을 사용하는 목적 함수에만 적용
        if (config_.usesBrightnessAnalysis())
        {
            if (
                candidate.getBrightInterferenceRatio() >
                    config_.maximumBrightInterferenceRatio
            )
            {
                return Status::ExcessiveBrightInterference;
            }

            if (
                candidate.getUnknownInterferenceRatio() >
                    config_.maximumUnknownInterferenceRatio
            )
            {
                return Status::ExcessiveUnknownInterference;
            }
        }

        return Status::Eligible;
    }

    // 4. 목적 함수 계산
    //
    // 목적 함수는 최소화 방식이다.
    // Cost가 낮을수록 우수한 후보이다.
    double ObservationScheduleScorer::calculateObjectiveCost(
        const ObservationScheduleCandidate& candidate
    ) const
    {
        using Objective = ObservationOptimizationObjective;

        switch (config_.objective)
        {
        case Objective::MinimizeGeometricInterference:
            return
                candidate.geometricPenalty +
                config_.unknownInterferencePenalty *
                    candidate.unknownPenalty;

        case Objective::MinimizeBrightInterference:
            return
                candidate.brightnessPenalty +
                config_.unknownInterferencePenalty *
                    candidate.unknownPenalty;

        case Objective::Balanced:
        {
            const double weightedCost =
                config_.geometricInterferenceWeight *
                    candidate.geometricPenalty +

                config_.brightInterferenceWeight *
                    candidate.brightnessPenalty +

                config_.targetAltitudeWeight *
                    candidate.altitudePenalty +

                config_.delayWeight *
                    candidate.delayPenalty;

            return
                weightedCost / config_.getTotalWeight() +
                config_.unknownInterferencePenalty *
                    candidate.unknownPenalty;
        }
        }

        throw std::logic_error(
            "Unsupported optimization objective."
        );
    }

    // 5. 후보 스케줄 평가
    void ObservationScheduleScorer::score(
        ObservationScheduleCandidate& candidate,
        const ObservationOptimizationRequest& request
    ) const
    {
        validateCandidate(candidate, request);

        candidate.rank = 0;

        candidate.objectiveCost =
            std::numeric_limits<double>::infinity();

        // 5-1. 관측 조건 재계산
        candidate.targetVisibilitySatisfied =
            candidate.minimumTargetAltitudeDeg > 0.0 &&
            candidate.minimumTargetAltitudeDeg >=
                config_.minimumTargetAltitudeDeg;

        candidate.darkSkySatisfied =
            candidate.maximumSolarAltitudeDeg <=
                config_.maximumSolarAltitudeDeg;

        // 5-2. 기하학적 방해 패널티
        candidate.geometricPenalty =
            candidate.getGeometricInterferenceRatio();

        // 5-3. 밝기 기반 방해 패널티
        candidate.brightnessPenalty =
            candidate.brightnessAnalysisPerformed
                ? candidate.getBrightInterferenceRatio()
                : 0.0;

        // 5-4. 천체 고도 패널티
        // 고도가 높을수록 패널티가 감소한다.
        candidate.altitudePenalty = std::clamp(
            1.0 - candidate.averageTargetAltitudeDeg / 90.0,
            0.0,
            1.0
        );

        // 5-5. 시작 시각 지연 패널티
        const double maximumDelay =
            request.getMaximumDelaySeconds();

        candidate.delayPenalty =
            maximumDelay > 0.0
                ? std::clamp(
                    candidate.delaySeconds / maximumDelay,
                    0.0,
                    1.0
                )
                : 0.0;

        // 5-6. 미확인 방해 패널티
        candidate.unknownPenalty =
            config_.usesBrightnessAnalysis()
                ? candidate.getUnknownInterferenceRatio()
                : 0.0;

        // 불완전한 분석 범위를 허용하더라도
        // 확인되지 않은 구간을 무방해로 간주하지 않는다.
        if (
            !candidate.geometricCoverageComplete ||
            (
                config_.usesBrightnessAnalysis() &&
                !candidate.brightnessCoverageComplete
            )
        )
        {
            candidate.unknownPenalty = 1.0;
            candidate.qualityWarnings = true;
        }

        // 5-7. 제약 조건 검사
        candidate.status = classify(candidate);

        if (!candidate.isEligible())
        {
            return;
        }

        // 5-8. 최종 목적 함수 계산
        candidate.objectiveCost =
            calculateObjectiveCost(candidate);

        if (!std::isfinite(candidate.objectiveCost))
        {
            throw std::logic_error(
                "Invalid candidate objective cost."
            );
        }
    }

    // 6. 후보 상태 문자열 변환
    const char* ObservationScheduleScorer::statusToString(
        ObservationCandidateStatus status
    ) noexcept
    {
        using Status = ObservationCandidateStatus;

        switch (status)
        {
        case Status::NotEvaluated:
            return "Not Evaluated";

        case Status::TargetBelowMinimumAltitude:
            return "Target Below Minimum Altitude";

        case Status::SkyTooBright:
            return "Sky Too Bright";

        case Status::IncompleteCoverage:
            return "Incomplete Coverage";

        case Status::ExcessiveGeometricInterference:
            return "Excessive Geometric Interference";

        case Status::ExcessiveBrightInterference:
            return "Excessive Bright Interference";

        case Status::ExcessiveUnknownInterference:
            return "Excessive Unknown Interference";

        case Status::Eligible:
            return "Eligible";
        }

        return "Unknown";
    }

    // 7. 목적 함수 문자열 변환
    const char* ObservationScheduleScorer::objectiveToString(
        ObservationOptimizationObjective objective
    ) noexcept
    {
        using Objective = ObservationOptimizationObjective;

        switch (objective)
        {
        case Objective::MinimizeGeometricInterference:
            return "Minimize Geometric Interference";

        case Objective::MinimizeBrightInterference:
            return "Minimize Bright Interference";

        case Objective::Balanced:
            return "Balanced";
        }

        return "Unknown";
    }
}