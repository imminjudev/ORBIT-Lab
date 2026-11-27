#include "conjunction/EncounterAnalyzer.hpp"
#include "conjunction/RelativeMotionCalculator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        constexpr double EPSILON = 1e-12;

        double secondsBetween(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        )
        {
            return std::chrono::duration<double>(
                end - start
            ).count();
        }

        void validateMotion(
            const RelativeMotion& motion,
            int primaryId,
            int secondaryId
        )
        {
            if (motion.primaryNoradId != primaryId ||
                motion.secondaryNoradId != secondaryId ||
                !std::isfinite(motion.distance) ||
                motion.distance < 0.0)
            {
                throw std::invalid_argument(
                    "Invalid encounter motion"
                );
            }
        }
    }

    EncounterAnalyzer::EncounterAnalyzer(
        double timeTolerance
    )
        : timeTolerance_(timeTolerance)
    {
        if (!std::isfinite(timeTolerance_) ||
            timeTolerance_ <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid encounter time tolerance"
            );
        }
    }

    double EncounterAnalyzer::getTimeTolerance() const
    {
        return timeTolerance_;
    }

    // --------------------------------
    // 1. RTN 좌표계 생성
    // --------------------------------

    RTNFrame EncounterAnalyzer::createRTNFrame(
        const SatelliteState& primary
    )
    {
        const double positionMagnitude =
            primary.position.magnitude();

        const double speed =
            primary.velocity.magnitude();

        if (!std::isfinite(positionMagnitude) ||
            !std::isfinite(speed) ||
            positionMagnitude <= EPSILON ||
            speed <= EPSILON)
        {
            throw std::invalid_argument(
                "Invalid primary orbital state"
            );
        }

        // R: Radial
        const Vector3 radial =
            primary.position.normalized();

        // 궤도면 수직 방향
        const Vector3 angularMomentum =
            primary.position.cross(
                primary.velocity
            );

        const double momentumMagnitude =
            angularMomentum.magnitude();

        // 위치와 속도가 평행하면
        // 궤도면을 정의할 수 없음
        if (!std::isfinite(momentumMagnitude) ||
            momentumMagnitude <=
                EPSILON * positionMagnitude * speed)
        {
            throw std::invalid_argument(
                "Cannot define RTN orbital plane"
            );
        }

        // N: Normal
        const Vector3 normal =
            angularMomentum.normalized();

        // T: Transverse
        const Vector3 transverse =
            normal.cross(radial).normalized();

        RTNFrame frame;

        frame.radial = radial;
        frame.transverse = transverse;
        frame.normal = normal;

        return frame;
    }

    // --------------------------------
    // 2. TEME -> RTN 벡터 투영
    // --------------------------------

    Vector3 EncounterAnalyzer::projectToRTN(
        const Vector3& vector,
        const RTNFrame& frame
    )
    {
        return Vector3(
            vector.dot(frame.radial),
            vector.dot(frame.transverse),
            vector.dot(frame.normal)
        );
    }

    // --------------------------------
    // 3. 두 속도 벡터 사이 각도
    // --------------------------------

    std::optional<double>
    EncounterAnalyzer::calculateAngle(
        const Vector3& first,
        const Vector3& second
    )
    {
        const double firstMagnitude =
            first.magnitude();

        const double secondMagnitude =
            second.magnitude();

        if (!std::isfinite(firstMagnitude) ||
            !std::isfinite(secondMagnitude))
        {
            throw std::invalid_argument(
                "Invalid velocity vector"
            );
        }

        // 영벡터의 방향은 정의할 수 없음
        if (firstMagnitude <= EPSILON ||
            secondMagnitude <= EPSILON)
        {
            return std::nullopt;
        }

        const Vector3 firstUnit =
            first.normalized();

        const Vector3 secondUnit =
            second.normalized();

        const double cosine =
            std::clamp(
                firstUnit.dot(secondUnit),
                -1.0,
                1.0
            );

        const double sine =
            firstUnit.cross(secondUnit)
                     .magnitude();

        // atan2를 이용하면 0도와 180도
        // 부근에서도 비교적 안정적
        const double angleRadians =
            std::atan2(sine, cosine);

        return angleRadians
            * 180.0
            / std::numbers::pi_v<double>;
    }

    // --------------------------------
    // 4. 근접 접근 기하학 분석
    // --------------------------------

    EncounterGeometry
    EncounterAnalyzer::calculateGeometry(
        const SatelliteState& primary,
        const SatelliteState& secondary
    )
    {
        EncounterGeometry geometry;

        geometry.motion =
            RelativeMotionCalculator::calculate(
                primary,
                secondary
            );

        geometry.frame =
            createRTNFrame(primary);

        geometry.primarySpeed =
            primary.velocity.magnitude();

        geometry.secondarySpeed =
            secondary.velocity.magnitude();

        geometry.relativePositionRTN =
            projectToRTN(
                geometry.motion.relativePosition,
                geometry.frame
            );

        geometry.relativeVelocityRTN =
            projectToRTN(
                geometry.motion.relativeVelocity,
                geometry.frame
            );

        geometry.encounterAngleDeg =
            calculateAngle(
                primary.velocity,
                secondary.velocity
            );

        return geometry;
    }

    // --------------------------------
    // 5. 진입 / 이탈 경계 정밀 탐색
    // --------------------------------

    EncounterAnalyzer::BoundaryResult
    EncounterAnalyzer::refineBoundary(
        const RelativeMotion& inside,
        const RelativeMotion& outside,
        double threshold,
        const ClosestApproachRefiner::Evaluator&
            evaluator,
        std::size_t& evaluations
    ) const
    {
        if (inside.distance > threshold ||
            outside.distance <= threshold ||
            inside.timestamp == outside.timestamp)
        {
            throw std::invalid_argument(
                "Invalid encounter boundary bracket"
            );
        }

        auto insideTime = inside.timestamp;
        auto outsideTime = outside.timestamp;

        // 진입 경계와 이탈 경계 모두 처리
        double width = std::abs(
            secondsBetween(insideTime, outsideTime)
        );

        std::size_t iterations = 0;

        constexpr std::size_t MAX_ITERATIONS = 128;

        while (width > timeTolerance_ &&
               iterations < MAX_ITERATIONS)
        {
            const auto middle =
                insideTime +
                (outsideTime - insideTime) / 2;

            if (middle == insideTime ||
                middle == outsideTime)
            {
                throw std::runtime_error(
                    "Encounter time resolution limit"
                );
            }

            const auto motion =
                evaluator(middle);

            ++evaluations;
            ++iterations;

            validateMotion(
                motion,
                inside.primaryNoradId,
                inside.secondaryNoradId
            );

            if (motion.timestamp != middle)
            {
                throw std::runtime_error(
                    "Encounter timestamp mismatch"
                );
            }

            if (motion.distance <= threshold)
            {
                insideTime = middle;
            }
            else
            {
                outsideTime = middle;
            }

            width = std::abs(
                secondsBetween(
                    insideTime,
                    outsideTime
                )
            );
        }

        if (width > timeTolerance_)
        {
            throw std::runtime_error(
                "Encounter boundary did not converge"
            );
        }

        BoundaryResult result;

        // 기준 거리 이하인 쪽의 시각 반환
        result.timestamp = insideTime;
        result.intervalSeconds = width;

        return result;
    }

    // --------------------------------
    // 6. 기준 거리 이하 구간 탐색
    // --------------------------------

    EncounterInterval EncounterAnalyzer::findInterval(
        const ConjunctionScanResult& scan,
        const RelativeMotion& closest,
        const ClosestApproachRefiner::Evaluator&
            evaluator
    ) const
    {
        const auto& samples = scan.samples;

        const double threshold =
            scan.screeningThresholdKm;

        if (closest.distance > threshold)
        {
            throw std::invalid_argument(
                "Closest approach exceeds threshold"
            );
        }

        EncounterInterval interval;

        interval.entryTime = closest.timestamp;
        interval.exitTime = closest.timestamp;

        // --------------------------------
        // 왼쪽 탐색: 진입 시각
        // --------------------------------

        auto insideLeft = closest;

        // TCA보다 이전인 샘플부터 검사
        auto left = std::lower_bound(
            samples.begin(),
            samples.end(),
            closest.timestamp,

            [](const RelativeMotion& sample,
               const TimeUtils::TimePoint& time)
            {
                return sample.timestamp < time;
            }
        );

        bool entryFound = false;

        while (left != samples.begin())
        {
            --left;

            if (left->distance > threshold)
            {
                const auto boundary =
                    refineBoundary(
                        insideLeft,
                        *left,
                        threshold,
                        evaluator,
                        interval.evaluations
                    );

                interval.entryTime =
                    boundary.timestamp;

                interval.entryUncertaintySeconds =
                    boundary.intervalSeconds;

                entryFound = true;

                break;
            }

            insideLeft = *left;

            interval.entryTime =
                left->timestamp;
        }

        // 탐색 시작까지 기준 거리 이내
        if (!entryFound)
        {
            interval.entryTime =
                scan.searchStart;

            interval.clippedAtStart = true;
        }

        // --------------------------------
        // 오른쪽 탐색: 이탈 시각
        // --------------------------------

        auto insideRight = closest;

        // TCA보다 이후인 샘플부터 검사
        auto right = std::upper_bound(
            samples.begin(),
            samples.end(),
            closest.timestamp,

            [](const TimeUtils::TimePoint& time,
               const RelativeMotion& sample)
            {
                return time < sample.timestamp;
            }
        );

        bool exitFound = false;

        while (right != samples.end())
        {
            if (right->distance > threshold)
            {
                const auto boundary =
                    refineBoundary(
                        insideRight,
                        *right,
                        threshold,
                        evaluator,
                        interval.evaluations
                    );

                interval.exitTime =
                    boundary.timestamp;

                interval.exitUncertaintySeconds =
                    boundary.intervalSeconds;

                exitFound = true;

                break;
            }

            insideRight = *right;

            interval.exitTime =
                right->timestamp;

            ++right;
        }

        // 탐색 종료까지 기준 거리 이내
        if (!exitFound)
        {
            interval.exitTime =
                scan.searchEnd;

            interval.clippedAtEnd = true;
        }

        return interval;
    }

    // --------------------------------
    // 7. 최종 근접 접근 분석
    // --------------------------------

    ConjunctionCharacteristics EncounterAnalyzer::analyze(
        const ConjunctionScanResult& scan,
        const RefinementResult& refinement,
        const SatelliteState& primaryAtTCA,
        const SatelliteState& secondaryAtTCA,
        const ClosestApproachRefiner::Evaluator&
            evaluator
    ) const
    {
        if (!evaluator)
        {
            throw std::invalid_argument(
                "Missing encounter evaluator"
            );
        }

        if (scan.samples.size() < 2 ||
            scan.searchStart >= scan.searchEnd ||
            scan.samples.front().timestamp !=
                scan.searchStart ||
            scan.samples.back().timestamp !=
                scan.searchEnd ||
            !std::isfinite(scan.screeningThresholdKm) ||
            scan.screeningThresholdKm <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid encounter scan"
            );
        }

        // 평탄 구간과 미수렴 결과는
        // 정밀 TCA 분석 대상으로 사용하지 않음
        if (!refinement.converged ||
            !refinement.event.refined ||
            !refinement.event.closestApproach ||
            refinement.method ==
                RefinementMethod::SampledPlateau)
        {
            throw std::invalid_argument(
                "Refined closest approach is required"
            );
        }

        const auto& closest =
            refinement.event.closestApproach.value();

        validateMotion(
            closest,
            scan.primaryNoradId,
            scan.secondaryNoradId
        );

        if (closest.timestamp < scan.searchStart ||
            closest.timestamp > scan.searchEnd ||
            primaryAtTCA.timestamp != closest.timestamp ||
            secondaryAtTCA.timestamp != closest.timestamp ||
            primaryAtTCA.noradId != scan.primaryNoradId ||
            secondaryAtTCA.noradId != scan.secondaryNoradId ||
            refinement.event.searchStart != scan.searchStart ||
            refinement.event.searchEnd != scan.searchEnd ||
            refinement.event.screeningThresholdKm !=
                scan.screeningThresholdKm)
        {
            throw std::invalid_argument(
                "Refinement and satellite state mismatch"
            );
        }

        ConjunctionCharacteristics result;

        result.event = refinement.event;

        // 최근접 시점의 RTN 및 속도 분석
        result.geometry =
            calculateGeometry(
                primaryAtTCA,
                secondaryAtTCA
            );

        // 기존 정밀 탐색 결과와 재계산 결과 비교
        if (std::abs(
                result.geometry.motion.distance -
                closest.distance
            ) > 1e-6)
        {
            throw std::runtime_error(
                "Closest approach distance mismatch"
            );
        }

        // 기준 거리 이하인 경우에만 구간 탐색
        if (closest.distance <=
            scan.screeningThresholdKm)
        {
            result.interval =
                findInterval(
                    scan,
                    closest,
                    evaluator
                );
        }

        return result;
    }
}