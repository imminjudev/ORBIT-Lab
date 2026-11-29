#include "astronomy/FOVCrossingRefiner.hpp"

#include <chrono>
#include <cmath>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 생성자
    // ====================================

    FOVCrossingRefiner::FOVCrossingRefiner(
        const FOVCrossingConfig& config
    )
        : config_(config)
    {
        config_.validate();
    }

    const FOVCrossingConfig&
    FOVCrossingRefiner::getConfig() const noexcept
    {
        return config_;
    }

    // ====================================
    // 2. 시간 차이 계산
    // ====================================

    double FOVCrossingRefiner::secondsBetween(
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    )
    {
        return std::chrono::duration<double>(
            end - start
        ).count();
    }

    // ====================================
    // 3. 샘플 유효성 검사
    // ====================================

    void FOVCrossingRefiner::validateSample(
        const FOVCrossingSample& sample
    )
    {
        const double separation =
            sample.getAngularSeparationDeg();

        const double margin =
            sample.getDetectionMarginDeg();

        if (
            !std::isfinite(separation) ||
            separation < 0.0 ||
            separation > 180.0
        )
        {
            throw std::invalid_argument(
                "Invalid angular separation."
            );
        }

        if (!std::isfinite(margin))
        {
            throw std::invalid_argument(
                "Detection margin must be finite."
            );
        }

        const double satelliteAltitude =
            sample.satelliteDirection
                .horizontal.altitudeDeg;

        const double targetAltitude =
            sample.targetVisibility
                .horizontal.altitudeDeg;

        if (
            !std::isfinite(satelliteAltitude) ||
            satelliteAltitude < -90.0 ||
            satelliteAltitude > 90.0 ||

            !std::isfinite(targetAltitude) ||
            targetAltitude < -90.0 ||
            targetAltitude > 90.0 ||

            !std::isfinite(
                sample.getFOVMarginDeg()
            )
        )
        {
            throw std::invalid_argument(
                "Invalid observation sample."
            );
        }
    }

    // ====================================
    // 4. 식별 정보 일치 여부 검사
    // ====================================

    void FOVCrossingRefiner::validateIdentity(
        const FOVCrossingSample& reference,
        const FOVCrossingSample& sample
    )
    {
        if (
            reference.getNoradId() !=
                sample.getNoradId() ||

            reference.targetVisibility.targetId !=
                sample.targetVisibility.targetId
        )
        {
            throw std::invalid_argument(
                "Refinement samples must reference "
                "the same satellite and target."
            );
        }
    }

    // ====================================
    // 5. 평가 함수 실행 및 검증
    // ====================================

    FOVCrossingSample
    FOVCrossingRefiner::evaluateChecked(
        const Evaluator& evaluator,
        const TimeUtils::TimePoint& time,
        const FOVCrossingSample& reference
    )
    {
        if (!evaluator)
        {
            throw std::invalid_argument(
                "Evaluator must not be empty."
            );
        }

        FOVCrossingSample sample =
            evaluator(time);

        // 평가 함수가 요청한 시각과
        // 실제 반환한 시각이 일치해야 한다.
        if (sample.getTimestamp() != time)
        {
            throw std::runtime_error(
                "Evaluator returned an "
                "unexpected timestamp."
            );
        }

        validateSample(sample);

        validateIdentity(
            reference,
            sample
        );

        return sample;
    }

    // ====================================
    // 6. 최소 각거리 샘플 갱신
    // ====================================

    void FOVCrossingRefiner::updateBestSample(
        FOVCrossingSample& best,
        const FOVCrossingSample& candidate
    )
    {
        // 통과 조건을 충족하지 않는 샘플은
        // 최근접 결과로 저장하지 않는다.
        if (!candidate.isCrossingCandidate())
        {
            return;
        }

        const double bestAngle =
            best.getAngularSeparationDeg();

        const double candidateAngle =
            candidate.getAngularSeparationDeg();

        // 더 작은 각거리를 우선 선택한다.
        if (candidateAngle < bestAngle)
        {
            best = candidate;
        }

        // 동일한 각거리라면 더 이른 시각을
        // 선택하여 결과의 일관성을 유지한다.
        else if (
            candidateAngle == bestAngle &&
            candidate.getTimestamp() <
                best.getTimestamp()
        )
        {
            best = candidate;
        }
    }

    // ====================================
    // 7. 경계 정밀 탐색
    // ====================================

    FOVBoundaryRefinementResult
    FOVCrossingRefiner::refineBoundary(
        const FOVCrossingSample& left,
        const FOVCrossingSample& right,
        FOVBoundaryType type,
        const Evaluator& evaluator
    ) const
    {
        // ====================================
        // 7-1. 입력 검증
        // ====================================

        if (!evaluator)
        {
            throw std::invalid_argument(
                "Evaluator must not be empty."
            );
        }

        validateSample(left);
        validateSample(right);

        validateIdentity(left, right);

        if (
            left.getTimestamp() >=
                right.getTimestamp()
        )
        {
            throw std::invalid_argument(
                "Boundary search requires "
                "strictly increasing timestamps."
            );
        }

        const bool leftInside =
            left.isCrossingCandidate();

        const bool rightInside =
            right.isCrossingCandidate();

        // 진입 탐색: Outside -> Inside
        if (type == FOVBoundaryType::Entry)
        {
            if (leftInside || !rightInside)
            {
                throw std::invalid_argument(
                    "Entry boundary requires "
                    "Outside -> Inside samples."
                );
            }
        }

        // 이탈 탐색: Inside -> Outside
        else if (type == FOVBoundaryType::Exit)
        {
            if (!leftInside || rightInside)
            {
                throw std::invalid_argument(
                    "Exit boundary requires "
                    "Inside -> Outside samples."
                );
            }
        }

        else
        {
            throw std::invalid_argument(
                "Invalid boundary type."
            );
        }

        // ====================================
        // 7-2. 탐색 구간 초기화
        // ====================================

        FOVCrossingSample leftSample = left;
        FOVCrossingSample rightSample = right;

        FOVBoundaryRefinementResult result;

        result.type = type;

        // ====================================
        // 7-3. Bisection Search
        // ====================================

        for (
            std::size_t i = 0;
            i < config_.maxRefinementIterations;
            ++i
        )
        {
            const auto leftTime =
                leftSample.getTimestamp();

            const auto rightTime =
                rightSample.getTimestamp();

            const double intervalSeconds =
                secondsBetween(
                    leftTime,
                    rightTime
                );

            // 시간 허용 오차 도달
            if (
                intervalSeconds <=
                    config_.timeToleranceSeconds
            )
            {
                break;
            }

            // 계산량 제한 검사
            if (
                result.evaluations >=
                    config_.maxEvaluations
            )
            {
                break;
            }

            // 시간 자료형의 정밀도를 유지하면서
            // 중간 시각을 계산한다.
            const auto middleTime =
                leftTime +
                (rightTime - leftTime) / 2;

            // 시간 표현 정밀도에 따른
            // 무한 반복 방지
            if (
                middleTime <= leftTime ||
                middleTime >= rightTime
            )
            {
                break;
            }

            const FOVCrossingSample middleSample =
                evaluateChecked(
                    evaluator,
                    middleTime,
                    left
                );

            ++result.evaluations;
            ++result.iterations;

            const bool middleInside =
                middleSample.isCrossingCandidate();

            // ====================================
            // 7-4. 진입 경계 탐색
            // ====================================

            if (type == FOVBoundaryType::Entry)
            {
                if (middleInside)
                {
                    rightSample = middleSample;
                }
                else
                {
                    leftSample = middleSample;
                }
            }

            // ====================================
            // 7-5. 이탈 경계 탐색
            // ====================================

            else
            {
                if (middleInside)
                {
                    leftSample = middleSample;
                }
                else
                {
                    rightSample = middleSample;
                }
            }
        }

        // ====================================
        // 7-6. 최종 경계 결과 구성
        // ====================================

        if (type == FOVBoundaryType::Entry)
        {
            result.outsideSample = leftSample;
            result.insideSample = rightSample;
        }
        else
        {
            result.insideSample = leftSample;
            result.outsideSample = rightSample;
        }

        result.finalIntervalSeconds =
            secondsBetween(
                leftSample.getTimestamp(),
                rightSample.getTimestamp()
            );

        result.converged =
            result.finalIntervalSeconds <=
                config_.timeToleranceSeconds;

        return result;
    }

    // ====================================
    // 8. 최근접 방향 정밀 탐색
    // ====================================

    FOVClosestApproachRefinementResult
    FOVCrossingRefiner::refineClosestApproach(
        const FOVCrossingSample& left,
        const FOVCrossingSample& coarseMinimum,
        const FOVCrossingSample& right,
        const Evaluator& evaluator
    ) const
    {
        // ====================================
        // 8-1. 입력 검증
        // ====================================

        if (!evaluator)
        {
            throw std::invalid_argument(
                "Evaluator must not be empty."
            );
        }

        validateSample(left);
        validateSample(coarseMinimum);
        validateSample(right);

        validateIdentity(
            left,
            coarseMinimum
        );

        validateIdentity(
            left,
            right
        );

        if (
            left.getTimestamp() >
                coarseMinimum.getTimestamp() ||

            coarseMinimum.getTimestamp() >
                right.getTimestamp()
        )
        {
            throw std::invalid_argument(
                "Invalid closest approach "
                "time interval."
            );
        }

        if (
            !left.isCrossingCandidate() ||
            !coarseMinimum.isCrossingCandidate() ||
            !right.isCrossingCandidate()
        )
        {
            throw std::invalid_argument(
                "Closest approach refinement "
                "requires candidate samples."
            );
        }

        // ====================================
        // 8-2. 탐색 구간 초기화
        // ====================================

        auto leftTime =
            left.getTimestamp();

        auto rightTime =
            right.getTimestamp();

        FOVClosestApproachRefinementResult result;

        result.coarseMinimum = coarseMinimum;
        result.bestSample = coarseMinimum;

        // 구간 양쪽 끝도 최소 각거리 후보에
        // 포함한다.
        updateBestSample(
            result.bestSample,
            left
        );

        updateBestSample(
            result.bestSample,
            right
        );

        // ====================================
        // 8-3. Ternary Search
        // ====================================

        for (
            std::size_t i = 0;
            i < config_.maxRefinementIterations;
            ++i
        )
        {
            const double intervalSeconds =
                secondsBetween(
                    leftTime,
                    rightTime
                );

            if (
                intervalSeconds <=
                    config_.timeToleranceSeconds
            )
            {
                break;
            }

            // 삼분 탐색에는 반복당
            // 두 번의 평가가 필요하다.
            if (
                config_.maxEvaluations -
                    result.evaluations < 2
            )
            {
                break;
            }

            // 탐색 구간을 세 부분으로 나눈다.
            const auto third =
                (rightTime - leftTime) / 3;

            const auto firstTime =
                leftTime + third;

            const auto secondTime =
                rightTime - third;

            // 시간 자료형 표현 한계 검사
            if (
                firstTime <= leftTime ||
                secondTime >= rightTime ||
                firstTime >= secondTime
            )
            {
                break;
            }

            // ====================================
            // 8-4. 두 지점에서 각거리 평가
            // ====================================

            const FOVCrossingSample firstSample =
                evaluateChecked(
                    evaluator,
                    firstTime,
                    coarseMinimum
                );

            ++result.evaluations;

            const FOVCrossingSample secondSample =
                evaluateChecked(
                    evaluator,
                    secondTime,
                    coarseMinimum
                );

            ++result.evaluations;
            ++result.iterations;

            updateBestSample(
                result.bestSample,
                firstSample
            );

            updateBestSample(
                result.bestSample,
                secondSample
            );

            // ====================================
            // 8-5. 연속 통과 가정 검사
            // ====================================

            // 내부 구간이라고 가정했으나
            // 통과 조건을 만족하지 않는 지점이
            // 발견되면 탐색을 중단한다.
            if (
                !firstSample.isCrossingCandidate() ||
                !secondSample.isCrossingCandidate()
            )
            {
                result.encounteredNonCandidate =
                    true;

                break;
            }

            const double firstAngle =
                firstSample.getAngularSeparationDeg();

            const double secondAngle =
                secondSample.getAngularSeparationDeg();

            // ====================================
            // 8-6. 탐색 범위 축소
            // ====================================

            if (firstAngle < secondAngle)
            {
                // 최소 각거리가 왼쪽에
                // 존재한다고 가정한다.
                rightTime = secondTime;
            }
            else if (firstAngle > secondAngle)
            {
                // 최소 각거리가 오른쪽에
                // 존재한다고 가정한다.
                leftTime = firstTime;
            }
            else
            {
                // 두 값이 같다면 중앙 구간을
                // 계속 탐색한다.
                leftTime = firstTime;
                rightTime = secondTime;
            }
        }

        // ====================================
        // 8-7. 최종 결과 구성
        // ====================================

        result.finalIntervalSeconds =
            secondsBetween(
                leftTime,
                rightTime
            );

        result.converged =
            !result.encounteredNonCandidate &&

            result.finalIntervalSeconds <=
                config_.timeToleranceSeconds;

        return result;
    }
}