#include "astronomy/FOVCrossingAnalyzer.hpp"

#include "astronomy/TelescopePointing.hpp"
#include "astronomy/FOVGeometry.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        // ====================================
        // 1. 현재 탐색 중인 통과 이벤트
        // ====================================

        struct ActiveCrossing
        {
            FOVCrossingEvent event;

            // 첫 번째 및 마지막 포함 샘플
            FOVCrossingSample first;
            FOVCrossingSample last;

            // 최소 각거리 샘플 주변의
            // 왼쪽 및 오른쪽 샘플
            FOVCrossingSample bestLeft;
            FOVCrossingSample bestRight;

            // 최소 각거리 샘플 다음의
            // 오른쪽 샘플을 기다리는 상태
            bool awaitingRight{false};
        };

        double secondsBetween(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        )
        {
            return std::chrono::duration<double>(
                end - start
            ).count();
        }

        // 더 작은 각거리를 우선 선택한다.
        // 동일하면 더 이른 시각을 선택한다.
        bool isBetterSample(
            const FOVCrossingSample& candidate,
            const FOVCrossingSample& current
        )
        {
            const double candidateAngle =
                candidate.getAngularSeparationDeg();

            const double currentAngle =
                current.getAngularSeparationDeg();

            return
                candidateAngle < currentAngle ||

                (
                    candidateAngle == currentAngle &&

                    candidate.getTimestamp() <
                        current.getTimestamp()
                );
        }

        bool isValidAltitude(double altitudeDeg)
        {
            return
                std::isfinite(altitudeDeg) &&
                altitudeDeg >= -90.0 &&
                altitudeDeg <= 90.0;
        }
    }

    // ====================================
    // 2. 생성자
    // ====================================

    FOVCrossingAnalyzer::FOVCrossingAnalyzer(
        const FOVCrossingConfig& config
    )
        : config_(config),

          targetAnalyzer_(
              TargetVisibilityConfig{
                  config.minimumTargetAltitudeDeg
              }
          ),

          refiner_(config)
    {
        config_.validate();
    }

    const FOVCrossingConfig&
    FOVCrossingAnalyzer::getConfig()
        const noexcept
    {
        return config_;
    }

    // ====================================
    // 3. 탐색 범위 검사
    // ====================================

    void FOVCrossingAnalyzer::
        validateSearchInterval(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        )
    {
        if (start >= end)
        {
            throw std::invalid_argument(
                "Search end must be later "
                "than search start."
            );
        }

        // 시간 차이 계산에서 duration의
        // 표현 범위를 초과하지 않도록 검사한다.
        using Duration =
            TimeUtils::TimePoint::duration;

        const auto startDuration =
            start.time_since_epoch();

        const auto endDuration =
            end.time_since_epoch();

        if (
            startDuration < Duration::zero() &&

            endDuration >
                Duration::max() + startDuration
        )
        {
            throw std::invalid_argument(
                "Search interval exceeds "
                "the clock duration range."
            );
        }
    }

    // ====================================
    // 4. 개별 분석 샘플 검증
    // ====================================

    void FOVCrossingAnalyzer::validateSample(
        const FOVCrossingSample& sample,
        const TimeUtils::TimePoint& expectedTime
    ) const
    {
        // 위성 및 천체 시각 일치 검사
        if (
            sample.getTimestamp() != expectedTime ||

            sample.targetVisibility.timestamp !=
                expectedTime
        )
        {
            throw std::runtime_error(
                "Satellite and target timestamps "
                "must match the requested time."
            );
        }

        // 식별 정보 검사
        if (
            sample.getNoradId() <= 0 ||

            sample.targetVisibility.targetId.empty()
        )
        {
            throw std::invalid_argument(
                "Invalid satellite or target identity."
            );
        }

        // 거리 유효성 검사
        if (
            !std::isfinite(sample.getRangeKm()) ||
            sample.getRangeKm() <= 0.0
        )
        {
            throw std::invalid_argument(
                "Observation range must be "
                "finite and positive."
            );
        }

        // 구면 각거리 검사
        const double separation =
            sample.getAngularSeparationDeg();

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

        // 위성 및 천체 고도 검사
        if (
            !isValidAltitude(
                sample.satelliteDirection
                    .horizontal.altitudeDeg
            ) ||

            !isValidAltitude(
                sample.targetVisibility
                    .horizontal.altitudeDeg
            )
        )
        {
            throw std::invalid_argument(
                "Invalid horizontal altitude."
            );
        }

        // 관측 설정 일치 검사
        if (
            sample.minimumSatelliteAltitudeDeg !=
                config_.minimumSatelliteAltitudeDeg ||

            sample.targetVisibility.minimumAltitudeDeg !=
                config_.minimumTargetAltitudeDeg
        )
        {
            throw std::invalid_argument(
                "Sample altitude constraints "
                "do not match analyzer configuration."
            );
        }

        // 시야 여유각 및 경계 허용 오차 검사
        if (
            !std::isfinite(
                sample.getFOVMarginDeg()
            ) ||

            !std::isfinite(
                sample.containment.effectiveToleranceDeg
            ) ||

            sample.containment.effectiveToleranceDeg
                < 0.0 ||

            sample.containment.effectiveToleranceDeg
                > config_.boundaryToleranceDeg ||

            !std::isfinite(
                sample.getDetectionMarginDeg()
            )
        )
        {
            throw std::invalid_argument(
                "Invalid FOV detection margin "
                "or boundary tolerance."
            );
        }
    }

    // ====================================
    // 5. 특정 시각의 FOV 평가
    // ====================================

    FOVCrossingSample
    FOVCrossingAnalyzer::evaluate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const AstronomicalTarget& target,
        const FieldOfView& fieldOfView,
        const TimeUtils::TimePoint& time,
        double positionAngleDeg
    ) const
    {
        // ====================================
        // 5-1. 관측자 위치
        // ====================================

        const auto& location =
            observer.getLocation();

        // ====================================
        // 5-2. 위성 관측 방향 계산
        // ====================================

        SatelliteDirection direction =
            SatelliteDirectionCalculator::calculate(
                propagator,
                observer,
                time
            );

        // ====================================
        // 5-3. 천체 관측 가능 조건 계산
        // ====================================

        TargetVisibilityResult visibility =
            targetAnalyzer_.analyze(
                target,
                location.latitude,
                location.longitude,
                time
            );

        // ====================================
        // 5-4. 망원경 추적 방향 계산
        // ====================================

        const TelescopePointing pointing =
            TelescopePointing::fromVisibility(
                visibility,
                positionAngleDeg
            );

        // ====================================
        // 5-5. 위성의 시야 포함 여부 계산
        // ====================================

        FOVContainmentResult containment =
            FOVGeometry::evaluate(
                fieldOfView,
                pointing,
                direction.meanOfDateUnitDirection,
                config_.boundaryToleranceDeg
            );

        // ====================================
        // 5-6. 분석 샘플 구성
        // ====================================

        FOVCrossingSample sample;

        sample.satelliteDirection =
            std::move(direction);

        sample.targetVisibility =
            std::move(visibility);

        sample.containment =
            std::move(containment);

        sample.minimumSatelliteAltitudeDeg =
            config_.minimumSatelliteAltitudeDeg;

        validateSample(sample, time);

        return sample;
    }

    // ====================================
    // 6. SGP4 기반 통과 분석
    // ====================================

    FOVCrossingAnalysisResult
    FOVCrossingAnalyzer::analyze(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const AstronomicalTarget& target,
        const FieldOfView& fieldOfView,
        const std::string& satelliteName,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        double positionAngleDeg
    ) const
    {
        if (!propagator.isInitialized())
        {
            throw std::invalid_argument(
                "SGP4 propagator is not initialized."
            );
        }

        if (!std::isfinite(positionAngleDeg))
        {
            throw std::invalid_argument(
                "Position angle must be finite."
            );
        }

        // 실제 SGP4 평가를 공통 Evaluator로 연결한다.
        const Evaluator evaluator =
            [&](const TimeUtils::TimePoint& time)
            {
                return evaluate(
                    propagator,
                    observer,
                    target,
                    fieldOfView,
                    time,
                    positionAngleDeg
                );
            };

        return analyze(
            start,
            end,
            satelliteName,
            evaluator
        );
    }

    // ====================================
    // 7. 공통 시야 통과 탐색 알고리즘
    // ====================================

    FOVCrossingAnalysisResult
    FOVCrossingAnalyzer::analyze(
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const std::string& satelliteName,
        const Evaluator& evaluator
    ) const
    {
        // ====================================
        // 7-1. 입력 검증
        // ====================================

        validateSearchInterval(start, end);

        if (!evaluator)
        {
            throw std::invalid_argument(
                "Evaluator must not be empty."
            );
        }

        if (
            satelliteName.find_first_not_of(
                " \t\r\n\f\v"
            ) == std::string::npos
        )
        {
            throw std::invalid_argument(
                "Satellite name must not be empty."
            );
        }

        // ====================================
        // 7-2. 실제 시간 샘플링 간격 계산
        // ====================================

        using Duration =
            TimeUtils::TimePoint::duration;

        const double requestedStepSeconds =
            config_.getEffectiveStepSeconds();

        const auto totalDuration =
            end - start;

        Duration stepDuration;

        // 분석 구간이 샘플링 간격보다 짧으면
        // 시작 및 종료 시각만 기본 평가한다.
        if (
            requestedStepSeconds >=
                std::chrono::duration<double>(
                    totalDuration
                ).count()
        )
        {
            stepDuration = totalDuration;
        }
        else
        {
            stepDuration =
                std::chrono::duration_cast<Duration>(
                    std::chrono::duration<double>(
                        requestedStepSeconds
                    )
                );
        }

        if (stepDuration <= Duration::zero())
        {
            throw std::invalid_argument(
                "Sampling step is smaller than "
                "the clock resolution."
            );
        }

        // ====================================
        // 7-3. 분석 결과 초기화
        // ====================================

        FOVCrossingAnalysisResult result;

        result.satelliteName = satelliteName;

        result.startTime = start;
        result.endTime = end;

        result.config = config_;

        // 전체 평가 횟수 및 식별 정보 검증
        //
        // 기본 샘플링과 정밀 탐색이 동일한
        // 평가 횟수 제한을 공유하도록 구성한다.
        auto evaluateCounted =
            [&](const TimeUtils::TimePoint& time,
                bool refinement)
            {
                if (
                    result.getTotalEvaluations() >=
                        config_.maxEvaluations
                )
                {
                    throw std::runtime_error(
                        "FOV crossing analysis exceeded "
                        "the maximum evaluation budget."
                    );
                }

                FOVCrossingSample sample =
                    evaluator(time);

                if (refinement)
                {
                    ++result.refinementEvaluations;
                }
                else
                {
                    ++result.samplingEvaluations;
                }

                validateSample(sample, time);

                // 첫 평가에서 분석 대상 확정
                if (result.noradId == 0)
                {
                    result.noradId =
                        sample.getNoradId();

                    result.targetId =
                        sample.targetVisibility.targetId;

                    result.targetName =
                        sample.targetVisibility.targetName;

                    result.usedApproximateFrameTransform =
                        sample.usesApproximateFrameTransform();
                }
                else
                {
                    // 동일 분석에서 위성, 천체 및
                    // 좌표 변환 모델이 변경되면 안 된다.
                    if (
                        sample.getNoradId() !=
                            result.noradId ||

                        sample.targetVisibility.targetId !=
                            result.targetId ||

                        sample.usesApproximateFrameTransform()
                            != result.usedApproximateFrameTransform
                    )
                    {
                        throw std::runtime_error(
                            "Inconsistent satellite, target "
                            "or frame model during analysis."
                        );
                    }
                }

                return sample;
            };

        // Refiner에 전달할 공통 평가 함수
        const Evaluator refinementEvaluator =
            [&](const TimeUtils::TimePoint& time)
            {
                return evaluateCounted(
                    time,
                    true
                );
            };

        // 현재 통과 구간이 존재할 때만
        // ActiveCrossing 객체를 유지한다.
        std::optional<ActiveCrossing> active;

        // ====================================
        // 7-4. 신규 통과 이벤트 생성
        // ====================================

        auto beginEvent =
            [&](const FOVCrossingSample& first,
                const FOVBoundaryRefinementResult* boundary,
                bool clipped)
            {
                active.emplace();

                ActiveCrossing& current =
                    active.value();

                FOVCrossingEvent& event =
                    current.event;

                event.noradId =
                    result.noradId;

                event.satelliteName =
                    satelliteName;

                event.targetId =
                    result.targetId;

                event.targetName =
                    result.targetName;

                event.usedApproximateFrameTransform =
                    result.usedApproximateFrameTransform;

                event.entryClipped = clipped;

                event.sampleCount = 1;

                // 분석 시작 시점부터 시야 내부라면
                // 첫 샘플을 진입 시점으로 저장한다.
                event.entry = first;

                // 정상적인 진입 경계를 검출했다면
                // 정밀 탐색 결과를 저장한다.
                if (boundary != nullptr)
                {
                    event.entry =
                        boundary->insideSample;

                    event.entryRefined =
                        boundary->converged;

                    event.entryBoundaryWidthSeconds =
                        boundary->finalIntervalSeconds;

                    event.refinementEvaluations +=
                        boundary->evaluations;

                    if (!boundary->converged)
                    {
                        ++result.unconvergedBoundaries;
                    }
                }

                event.closestApproach = first;

                current.first = first;
                current.last = first;

                current.bestLeft = event.entry;
                current.bestRight = first;

                current.awaitingRight = true;
            };

        // ====================================
        // 7-5. 기존 통과 이벤트 갱신
        // ====================================

        auto updateEvent =
            [&](const FOVCrossingSample& sample)
            {
                ActiveCrossing& current =
                    active.value();

                FOVCrossingEvent& event =
                    current.event;

                ++event.sampleCount;

                // 새로운 최소 각거리 발견
                if (
                    isBetterSample(
                        sample,
                        event.closestApproach
                    )
                )
                {
                    // 최소 샘플 바로 이전의
                    // 포함 샘플을 왼쪽 경계로 저장한다.
                    current.bestLeft =
                        current.last;

                    event.closestApproach =
                        sample;

                    current.bestRight =
                        sample;

                    // 다음 포함 샘플을 기다린다.
                    current.awaitingRight =
                        true;
                }
                else if (current.awaitingRight)
                {
                    // 최소 샘플 바로 다음의
                    // 포함 샘플을 오른쪽 경계로 저장한다.
                    current.bestRight =
                        sample;

                    current.awaitingRight =
                        false;
                }

                current.last = sample;
            };

        // ====================================
        // 7-6. 통과 이벤트 종료 및 정밀화
        // ====================================

        auto finishEvent =
            [&](const FOVCrossingSample& last,
                const FOVBoundaryRefinementResult* boundary,
                bool clipped)
            {
                ActiveCrossing& current =
                    active.value();

                FOVCrossingEvent& event =
                    current.event;

                event.exitClipped = clipped;

                event.exit = last;

                // 실제 이탈 경계 정밀화 결과 저장
                if (boundary != nullptr)
                {
                    event.exit =
                        boundary->insideSample;

                    event.exitRefined =
                        boundary->converged;

                    event.exitBoundaryWidthSeconds =
                        boundary->finalIntervalSeconds;

                    event.refinementEvaluations +=
                        boundary->evaluations;

                    if (!boundary->converged)
                    {
                        ++result.unconvergedBoundaries;
                    }
                }

                // 최소 각거리 샘플 이후에
                // 추가 포함 샘플이 없었다면
                // 정밀화된 이탈 샘플을 사용한다.
                if (current.awaitingRight)
                {
                    current.bestRight =
                        event.exit;
                }

                // ====================================
                // 지역 최소 각거리 탐색 범위 설정
                // ====================================

                FOVCrossingSample localLeft =
                    current.bestLeft;

                FOVCrossingSample localRight =
                    current.bestRight;

                // 진입 경계가 기존 최소 샘플보다
                // 더 작은 각거리를 가질 수 있다.
                if (
                    isBetterSample(
                        event.entry,
                        event.closestApproach
                    )
                )
                {
                    event.closestApproach =
                        event.entry;

                    localLeft = event.entry;
                    localRight = current.first;
                }

                // 이탈 경계도 최소 각거리
                // 후보에 포함한다.
                if (
                    isBetterSample(
                        event.exit,
                        event.closestApproach
                    )
                )
                {
                    event.closestApproach =
                        event.exit;

                    localLeft = current.last;
                    localRight = event.exit;
                }

                // ====================================
                // 삼분 탐색 기반 최근접 방향 정밀화
                // ====================================

                if (
                    config_.refineClosestApproach &&

                    localLeft.getTimestamp() <
                        localRight.getTimestamp()
                )
                {
                    const auto refined =
                        refiner_.refineClosestApproach(
                            localLeft,
                            event.closestApproach,
                            localRight,
                            refinementEvaluator
                        );

                    event.refinementEvaluations +=
                        refined.evaluations;

                    if (refined.encounteredNonCandidate)
                    {
                        // 두 포함 샘플 사이에서
                        // 외부 샘플이 발견된 경우
                        // 통과 연속성을 신뢰할 수 없다.
                        //
                        // 기존 샘플 기반 최근접 결과를
                        // 유지하고 경고를 기록한다.
                        result
                            .suspectedDiscontinuousEvents
                            .push_back(
                                result.events.size()
                            );

                        event.closestApproachRefined =
                            false;
                    }
                    else
                    {
                        // 수렴하지 못하더라도
                        // 더 좋은 포함 샘플은 보존한다.
                        event.closestApproach =
                            refined.bestSample;

                        event.closestApproachRefined =
                            refined.converged;
                    }

                    if (!refined.converged)
                    {
                        ++result
                            .unconvergedClosestApproaches;
                    }
                }

                // ====================================
                // 최종 이벤트 검증 및 저장
                // ====================================

                if (!event.isValid())
                {
                    throw std::runtime_error(
                        "Generated FOV crossing "
                        "event is invalid."
                    );
                }

                result.events.push_back(
                    std::move(event)
                );

                active.reset();
            };

        // ====================================
        // 7-7. 첫 번째 시간 샘플 평가
        // ====================================

        FOVCrossingSample previous =
            evaluateCounted(
                start,
                false
            );

        if (previous.isCrossingCandidate())
        {
            ++result.candidateSamples;

            beginEvent(
                previous,
                nullptr,
                true
            );
        }

        auto currentTime = start;

        // ====================================
        // 7-8. 시간 기반 스트리밍 탐색
        // ====================================

        while (currentTime < end)
        {
            // 마지막 구간에서는 종료 시각을
            // 넘어가지 않도록 간격을 제한한다.
            const auto remaining =
                end - currentTime;

            const auto advance =
                std::min(
                    stepDuration,
                    remaining
                );

            const auto nextTime =
                currentTime + advance;

            if (nextTime <= currentTime)
            {
                throw std::runtime_error(
                    "Sampling time failed to advance."
                );
            }

            const double sampleGap =
                secondsBetween(
                    currentTime,
                    nextTime
                );

            result.maximumSampleGapSeconds =
                std::max(
                    result.maximumSampleGapSeconds,
                    sampleGap
                );

            // 다음 시간 샘플 평가
            FOVCrossingSample sample =
                evaluateCounted(
                    nextTime,
                    false
                );

            const bool previousInside =
                previous.isCrossingCandidate();

            const bool currentInside =
                sample.isCrossingCandidate();

            if (currentInside)
            {
                ++result.candidateSamples;
            }

            // ====================================
            // Case 1. Outside -> Inside
            // ====================================

            if (!previousInside && currentInside)
            {
                const auto boundary =
                    refiner_.refineBoundary(
                        previous,
                        sample,
                        FOVBoundaryType::Entry,
                        refinementEvaluator
                    );

                beginEvent(
                    sample,
                    &boundary,
                    false
                );
            }

            // ====================================
            // Case 2. Inside -> Inside
            // ====================================

            else if (previousInside && currentInside)
            {
                updateEvent(sample);
            }

            // ====================================
            // Case 3. Inside -> Outside
            // ====================================

            else if (previousInside && !currentInside)
            {
                const auto boundary =
                    refiner_.refineBoundary(
                        previous,
                        sample,
                        FOVBoundaryType::Exit,
                        refinementEvaluator
                    );

                finishEvent(
                    previous,
                    &boundary,
                    false
                );
            }

            // ====================================
            // Case 4. Outside -> Outside
            // ====================================

            // 새로운 통과 이벤트를 생성하지 않는다.
            // 두 샘플 사이의 짧은 통과는
            // 현재 방식으로 검출되지 않을 수 있다.

            previous = std::move(sample);

            currentTime = nextTime;
        }

        // ====================================
        // 7-9. 분석 종료 시점의 이벤트 처리
        // ====================================

        if (active.has_value())
        {
            // 분석 종료 시점에도 시야 내부라면
            // 실제 이탈 시각은 분석 범위 밖에 있다.
            finishEvent(
                previous,
                nullptr,
                true
            );
        }

        return result;
    }
}