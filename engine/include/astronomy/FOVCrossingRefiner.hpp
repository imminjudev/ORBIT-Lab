#pragma once

#include <cstddef>
#include <functional>

#include "core/TimeUtils.hpp"

#include "astronomy/FOVCrossingConfig.hpp"
#include "astronomy/FOVCrossingSample.hpp"

namespace orbit
{
    // 경계 탐색 유형
    enum class FOVBoundaryType
    {
        Entry,
        Exit
    };

    // ====================================
    // 1. 경계 정밀 탐색 결과
    // ====================================

    struct FOVBoundaryRefinementResult
    {
        FOVBoundaryType type{
            FOVBoundaryType::Entry
        };

        // 통과 조건을 충족하는 경계 측 샘플
        FOVCrossingSample insideSample;

        // 통과 조건을 충족하지 않는 경계 측 샘플
        FOVCrossingSample outsideSample;

        // 추가 평가 횟수
        std::size_t evaluations{0};

        // 반복 횟수
        std::size_t iterations{0};

        // 최종 경계 탐색 구간 폭 (seconds)
        double finalIntervalSeconds{0.0};

        // 시간 허용 오차 충족 여부
        bool converged{false};
    };

    // ====================================
    // 2. 최근접 방향 정밀 탐색 결과
    // ====================================

    struct FOVClosestApproachRefinementResult
    {
        // 정밀화 이전 최소 각거리 샘플
        FOVCrossingSample coarseMinimum;

        // 탐색 중 발견한 최소 각거리 샘플
        FOVCrossingSample bestSample;

        std::size_t evaluations{0};

        std::size_t iterations{0};

        double finalIntervalSeconds{0.0};

        bool converged{false};

        // 탐색 도중 통과 조건을 충족하지 않는
        // 샘플이 발견되었는지 여부
        bool encounteredNonCandidate{false};

        // 정밀화에 따른 각거리 개선량
        double getAngularImprovementDeg()
            const noexcept
        {
            return
                coarseMinimum
                    .getAngularSeparationDeg()
                -
                bestSample
                    .getAngularSeparationDeg();
        }
    };

    // ====================================
    // 3. FOV Crossing Refiner
    // ====================================

    class FOVCrossingRefiner
    {
    public:
        // 특정 시각의 전체 FOV 분석 결과를
        // 반환하는 평가 함수
        using Evaluator = std::function<
            FOVCrossingSample(
                const TimeUtils::TimePoint&
            )
        >;

    private:
        FOVCrossingConfig config_;

        static double secondsBetween(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        );

        static void validateSample(
            const FOVCrossingSample& sample
        );

        static void validateIdentity(
            const FOVCrossingSample& reference,
            const FOVCrossingSample& sample
        );

        static FOVCrossingSample evaluateChecked(
            const Evaluator& evaluator,
            const TimeUtils::TimePoint& time,
            const FOVCrossingSample& reference
        );

        // 더 작은 각거리를 가지는 샘플 선택
        static void updateBestSample(
            FOVCrossingSample& best,
            const FOVCrossingSample& candidate
        );

    public:
        explicit FOVCrossingRefiner(
            const FOVCrossingConfig& config = {}
        );

        const FOVCrossingConfig&
        getConfig() const noexcept;

        // ====================================
        // 4. 경계 정밀 탐색
        // ====================================

        // Entry: left=Outside, right=Inside
        // Exit : left=Inside, right=Outside
        FOVBoundaryRefinementResult refineBoundary(
            const FOVCrossingSample& left,
            const FOVCrossingSample& right,
            FOVBoundaryType type,
            const Evaluator& evaluator
        ) const;

        // ====================================
        // 5. 최근접 방향 정밀 탐색
        // ====================================

        // 세 샘플 모두 통과 조건을 만족해야 한다.
        //
        // left.time <= coarseMinimum.time <= right.time
        //
        // 지역 최소 각거리 탐색에 사용한다.
        FOVClosestApproachRefinementResult
        refineClosestApproach(
            const FOVCrossingSample& left,
            const FOVCrossingSample& coarseMinimum,
            const FOVCrossingSample& right,
            const Evaluator& evaluator
        ) const;
    };
}