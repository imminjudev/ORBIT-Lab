
#include "conjunction/ClosestApproachRefiner.hpp"

#include <cmath>
#include <stdexcept>
#include <chrono>

namespace orbit
{
    namespace
    {
        double intervalSeconds(
            const TimeUtils::TimePoint& left,
            const TimeUtils::TimePoint& right
        )
        {
            return std::chrono::duration<double>(
                right - left
            ).count();
        }
    }

    ClosestApproachRefiner::ClosestApproachRefiner(
        double timeTolerance
    )
        : timeTolerance_(timeTolerance)
    {
        if (!std::isfinite(timeTolerance_) ||
            timeTolerance_ <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid refinement time tolerance"
            );
        }
    }

    double ClosestApproachRefiner::
    getTimeTolerance() const
    {
        return timeTolerance_;
    }

    // 거리 제곱 미분값의 절반
    double ClosestApproachRefiner::calculateGradient(
        const RelativeMotion& motion
    )
    {
        const double gradient =
            motion.relativePosition.dot(
                motion.relativeVelocity
            );

        if (!std::isfinite(gradient))
        {
            throw std::runtime_error(
                "Non-finite distance gradient"
            );
        }

        return gradient;
    }

    RefinementResult ClosestApproachRefiner::refine(
        const ConjunctionScanResult& scan,
        const LocalMinimumCandidate& candidate,
        const Evaluator& evaluator,
        RefinementMethod method
    ) const
    {
        // 1. 입력 검증
        if (!evaluator)
        {
            throw std::invalid_argument(
                "Missing relative motion evaluator"
            );
        }

        if (method != RefinementMethod::Bisection &&
            method != RefinementMethod::TernarySearch)
        {
            throw std::invalid_argument(
                "Invalid requested refinement method"
            );
        }

        if (scan.samples.size() < 2 ||
            scan.searchStart >= scan.searchEnd ||
            !std::isfinite(scan.screeningThresholdKm) ||
            scan.screeningThresholdKm <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid conjunction scan"
            );
        }

        if (candidate.rightIndex >= scan.samples.size() ||
            candidate.leftIndex >= candidate.rightIndex ||
            candidate.plateauStartIndex <
                candidate.leftIndex ||
            candidate.minimumIndex <
                candidate.plateauStartIndex ||
            candidate.plateauEndIndex <
                candidate.minimumIndex ||
            candidate.plateauEndIndex >
                candidate.rightIndex)
        {
            throw std::invalid_argument(
                "Invalid local minimum candidate"
            );
        }

        // 2. 기존 샘플 재사용
        const auto& leftSample =
            scan.samples.at(candidate.leftIndex);

        const auto& rightSample =
            scan.samples.at(candidate.rightIndex);

        const auto& centerSample =
            scan.samples.at(candidate.minimumIndex);

        auto left = leftSample.timestamp;
        auto right = rightSample.timestamp;

        if (left >= right ||
            left < scan.searchStart ||
            right > scan.searchEnd ||
            centerSample.timestamp < left ||
            centerSample.timestamp > right)
        {
            throw std::invalid_argument(
                "Invalid refinement bracket"
            );
        }

        // 3. 결과 객체 초기화
        RefinementResult result;

        result.method = method;
        result.coarseMinimum = centerSample;

        result.event.primaryNoradId =
            scan.primaryNoradId;

        result.event.secondaryNoradId =
            scan.secondaryNoradId;

        result.event.searchStart = scan.searchStart;
        result.event.searchEnd = scan.searchEnd;

        result.event.screeningThresholdKm =
            scan.screeningThresholdKm;

        auto validateMotion =
            [&](const RelativeMotion& motion,
                const TimeUtils::TimePoint& time)
        {
            if (motion.timestamp != time ||
                motion.primaryNoradId != scan.primaryNoradId ||
                motion.secondaryNoradId != scan.secondaryNoradId ||
                !std::isfinite(motion.distance) ||
                motion.distance < 0.0)
            {
                throw std::runtime_error(
                    "Invalid refinement sample"
                );
            }
        };

        validateMotion(leftSample, left);
        validateMotion(rightSample, right);
        validateMotion(
            centerSample,
            centerSample.timestamp
        );

        // 기존 최소 샘플을 초기 최적값으로 사용
        auto best = centerSample;

        auto updateBest =
            [&](const RelativeMotion& motion)
        {
            if (motion.distance < best.distance)
            {
                best = motion;
            }
        };

        updateBest(leftSample);
        updateBest(rightSample);

        // 신규 궤도 계산 및 연산 횟수 기록
        auto evaluate =
            [&](const TimeUtils::TimePoint& time)
        {
            auto motion = evaluator(time);

            ++result.evaluations;

            validateMotion(motion, time);

            updateBest(motion);

            return motion;
        };

        // 4. 전체 샘플이 평탄한 경우
        //
        // 모든 샘플이 같다고 해서 연속 함수도
        // 완전히 일정하다는 보장은 없음.
        // 따라서 유일한 TCA를 확정하지 않음.
        if (candidate.isPlateau() &&
            candidate.plateauStartIndex == 0 &&
            candidate.plateauEndIndex ==
                scan.samples.size() - 1)
        {
            result.method =
                RefinementMethod::SampledPlateau;

            result.event.closestApproach = best;

            result.event.minimumAtBoundary = true;
            result.event.refined = false;

            result.finalIntervalSeconds =
                intervalSeconds(left, right);

            return result;
        }

        // 5. 이분법 사용 가능 여부 검사
        if (result.method == RefinementMethod::Bisection)
        {
            const double leftGradient =
                calculateGradient(leftSample);

            const double rightGradient =
                calculateGradient(rightSample);

            // 접근 -> 이탈 부호 변화가 필요
            if (!(leftGradient < 0.0 &&
                  rightGradient > 0.0))
            {
                result.method =
                    RefinementMethod::TernarySearch;

                result.usedFallback = true;
            }
        }

        // 6. 거리 변화율 기반 이분법
        if (result.method == RefinementMethod::Bisection)
        {
            while (
                intervalSeconds(left, right) >
                    timeTolerance_ &&
                result.iterations < MAX_ITERATIONS
            )
            {
                const auto middle =
                    left + (right - left) / 2;

                if (middle <= left || middle >= right)
                {
                    throw std::runtime_error(
                        "Refinement time resolution limit"
                    );
                }

                const auto motion =
                    evaluate(middle);

                const double gradient =
                    calculateGradient(motion);

                ++result.iterations;

                if (gradient < 0.0)
                {
                    left = middle;
                }
                else if (gradient > 0.0)
                {
                    right = middle;
                }
                else
                {
                    // 계산상 정확히 0인 근 발견
                    left = middle;
                    right = middle;

                    break;
                }
            }
        }

        // 7. 거리 함수 기반 삼분 탐색
        else
        {
            while (
                intervalSeconds(left, right) >
                    timeTolerance_ &&
                result.iterations < MAX_ITERATIONS
            )
            {
                const auto third =
                    (right - left) / 3;

                const auto m1 = left + third;
                const auto m2 = right - third;

                if (m1 <= left ||
                    m2 >= right ||
                    m1 >= m2)
                {
                    throw std::runtime_error(
                        "Refinement time resolution limit"
                    );
                }

                const auto first = evaluate(m1);
                const auto second = evaluate(m2);

                ++result.iterations;

                if (first.distance < second.distance)
                {
                    right = m2;
                }
                else if (
                    first.distance > second.distance
                )
                {
                    left = m1;
                }
                else
                {
                    left = m1;
                    right = m2;
                }
            }
        }

        // 8. 수렴 여부 검사
        result.finalIntervalSeconds =
            intervalSeconds(left, right);

        result.converged =
            result.finalIntervalSeconds <=
                timeTolerance_;

        // 최종 구간의 양 끝 및 중앙 평가
        // 단, 이미 단일 시각으로 수렴한 경우 생략
        if (left < right)
        {
            evaluate(left);

            const auto middle =
                left + (right - left) / 2;

            if (middle > left && middle < right)
            {
                evaluate(middle);
            }

            evaluate(right);
        }

        // 9. 최근접 접근 이벤트 생성
        result.event.closestApproach = best;

        result.event.minimumAtBoundary =
            best.timestamp == scan.searchStart ||
            best.timestamp == scan.searchEnd;

        result.event.refined = result.converged;

        return result;
    }

    std::string ClosestApproachRefiner::methodToString(
        RefinementMethod method
    )
    {
        switch (method)
        {
        case RefinementMethod::TernarySearch:
            return "Ternary Search";

        case RefinementMethod::Bisection:
            return "Bisection";

        case RefinementMethod::SampledPlateau:
            return "Sampled Plateau";

        default:
            throw std::invalid_argument(
                "Unknown refinement method"
            );
        }
    }
}
