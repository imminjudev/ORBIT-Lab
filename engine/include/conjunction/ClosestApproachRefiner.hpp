
#pragma once

#include <cstddef>
#include <functional>
#include <string>

#include "conjunction/ConjunctionScan.hpp"
#include "conjunction/ConjunctionEvent.hpp"

namespace orbit
{
    // 정밀 탐색 알고리즘 종류
    enum class RefinementMethod
    {
        TernarySearch,
        Bisection,
        SampledPlateau
    };

    // 하나의 지역 최솟값 정밀 탐색 결과
    struct RefinementResult
    {
        ConjunctionEvent event;

        // 정밀화 이전의 최소 거리 샘플
        RelativeMotion coarseMinimum;

        // 실제 사용된 알고리즘
        RefinementMethod method{
            RefinementMethod::TernarySearch
        };

        // 추가 상대 운동 계산 횟수
        std::size_t evaluations{0};

        // 반복 횟수
        std::size_t iterations{0};

        // 마지막 탐색 구간 폭 (seconds)
        double finalIntervalSeconds{0.0};

        // 이분법에서 삼분 탐색으로 전환 여부
        bool usedFallback{false};

        // 정밀 탐색 구간 수렴 여부
        bool converged{false};

        double getDistanceImprovement() const
        {
            if (!event.closestApproach)
            {
                return 0.0;
            }

            return coarseMinimum.distance -
                   event.closestApproach->distance;
        }
    };

    class ClosestApproachRefiner
    {
    public:
        // 특정 시각의 상대 운동을 반환하는 함수
        using Evaluator = std::function<
            RelativeMotion(
                const TimeUtils::TimePoint&
            )
        >;

    private:
        double timeTolerance_;

        static constexpr std::size_t
            MAX_ITERATIONS = 128;

        static double calculateGradient(
            const RelativeMotion& motion
        );

    public:
        explicit ClosestApproachRefiner(
            double timeTolerance = 0.1
        );

        double getTimeTolerance() const;

        // 지역 최솟값 후보 정밀화
        RefinementResult refine(
            const ConjunctionScanResult& scan,
            const LocalMinimumCandidate& candidate,
            const Evaluator& evaluator,
            RefinementMethod method =
                RefinementMethod::Bisection
        ) const;

        static std::string methodToString(
            RefinementMethod method
        );
    };
}
