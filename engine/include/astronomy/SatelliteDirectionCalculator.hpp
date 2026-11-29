#pragma once

#include "astronomy/SatelliteDirection.hpp"

#include "coordinates/CoordinateTransform.hpp"

#include "observation/Observer.hpp"

#include "propagation/SGP4Propagator.hpp"

#include "satellite/SatelliteState.hpp"

namespace orbit
{
    // 관측자 기준 위성 방향을 계산하는 클래스
    class SatelliteDirectionCalculator
    {
    private:
        // 각도 변환
        static double degreesToRadians(
            double degrees
        ) noexcept;

        // 벡터 유효성 검사
        static void validateFiniteVector(
            const Vector3& vector
        );

        // ENU 방향 벡터를 관측 시점 기준
        // 근사 평균 적도 방향으로 변환한다.
        static Vector3 enuToMeanOfDateDirection(
            const Vector3& enuUnitDirection,
            double latitudeDeg,
            double localSiderealDeg
        );

    public:
        SatelliteDirectionCalculator() = delete;

        // ====================================
        // 1. SGP4 기반 방향 계산
        // ====================================

        static SatelliteDirection calculate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& time
        );

        // ====================================
        // 2. TEME 상태 기반 방향 계산
        // ====================================

        // 이미 전파된 위성 상태를 재사용한다.
        //
        // 입력 SatelliteState의 위치 및 속도는
        // 반드시 TEME 좌표계여야 한다.
        static SatelliteDirection calculate(
            const SatelliteState& temeState,
            const Observer& observer
        );

        // ====================================
        // 3. 지구 고정 상태 기반 방향 계산
        // ====================================

        // 기존 EarthFixedState의 좌표 변환
        // 규약을 사용한다.
        //
        // 합성 데이터 검증 및 기존 계산 결과
        // 재사용을 지원한다.
        static SatelliteDirection calculateFromECEF(
            const EarthFixedState& earthFixedState,
            const Observer& observer
        );
    };
}