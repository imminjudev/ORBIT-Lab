
#include "conjunction/RelativeMotionCalculator.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    // 위성 상태를 이용한 상대 운동 계산
    RelativeMotion RelativeMotionCalculator::calculate(
        const SatelliteState& primary,
        const SatelliteState& secondary
    )
    {
        // 같은 시각의 위성 상태인지 검사
        if (primary.timestamp !=
            secondary.timestamp)
        {
            throw std::invalid_argument(
                "Satellite timestamps differ"
            );
        }

        // 위성 식별 번호 검사
        if (primary.noradId <= 0 ||
            secondary.noradId <= 0)
        {
            throw std::invalid_argument(
                "Invalid satellite NORAD ID"
            );
        }

        // 동일 위성 비교 방지
        if (primary.noradId ==
            secondary.noradId)
        {
            throw std::invalid_argument(
                "Cannot compare a satellite with itself"
            );
        }

        RelativeMotion result;

        result.primaryNoradId =
            primary.noradId;

        result.secondaryNoradId =
            secondary.noradId;

        result.timestamp =
            primary.timestamp;

        // 1. 상대 위치 벡터
        result.relativePosition =
            secondary.position
            - primary.position;

        // 2. 상대 속도 벡터
        result.relativeVelocity =
            secondary.velocity
            - primary.velocity;

        // 3. 위성 사이의 거리
        result.distance =
            result.relativePosition.magnitude();

        // 4. 상대 속도 크기
        result.relativeSpeed =
            result.relativeVelocity.magnitude();

        // 계산 결과 검증
        if (!std::isfinite(result.distance) ||
            !std::isfinite(result.relativeSpeed))
        {
            throw std::invalid_argument(
                "Non-finite relative motion data"
            );
        }

        // 5. 동일 위치에 대한 예외 처리
        if (result.distance <=
            DISTANCE_EPSILON)
        {
            result.rangeRate = std::nullopt;

            result.motionState =
                MotionState::Undefined;

            return result;
        }

        // 6. 상대 위치 방향 단위 벡터
        const Vector3 direction =
            result.relativePosition.normalized();

        // 7. 거리 변화율 계산
        const double rate =
            direction.dot(
                result.relativeVelocity
            );

        if (!std::isfinite(rate))
        {
            throw std::runtime_error(
                "Invalid range rate"
            );
        }

        result.rangeRate = rate;

        // 8. 접근 및 이탈 상태 판정
        if (rate < -RANGE_RATE_EPSILON)
        {
            result.motionState =
                MotionState::Approaching;
        }
        else if (rate > RANGE_RATE_EPSILON)
        {
            result.motionState =
                MotionState::Separating;
        }
        else
        {
            result.motionState =
                MotionState::StationaryRange;
        }

        return result;
    }

    // SGP4 기반 상대 운동 계산
    RelativeMotion RelativeMotionCalculator::evaluate(
        const SGP4Propagator& primary,
        const SGP4Propagator& secondary,
        const TimeUtils::TimePoint& time
    )
    {
        // 초기화 여부 검사
        if (!primary.isInitialized() ||
            !secondary.isInitialized())
        {
            throw std::logic_error(
                "SGP4 propagator is not initialized"
            );
        }

        // 같은 시각의 첫 번째 위성 상태
        const auto primaryState =
            primary.propagate(time);

        // 같은 시각의 두 번째 위성 상태
        const auto secondaryState =
            secondary.propagate(time);

        // 두 위성 모두 TEME 좌표 사용
        return calculate(
            primaryState,
            secondaryState
        );
    }

    // 상대 운동 상태 문자열 변환
    std::string
    RelativeMotionCalculator::motionStateToString(
        MotionState state
    )
    {
        switch (state)
        {
        case MotionState::Approaching:
            return "Approaching";

        case MotionState::Separating:
            return "Separating";

        case MotionState::StationaryRange:
            return "Stationary Range";

        case MotionState::Undefined:
            return "Undefined";

        default:
            throw std::invalid_argument(
                "Unknown motion state"
            );
        }
    }
}
