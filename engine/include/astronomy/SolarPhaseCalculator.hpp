#pragma once

#include "core/Vector3.hpp"
#include "satellite/SatelliteState.hpp"
#include "observation/Observer.hpp"

namespace orbit
{
    // 태양 위상각 및 확산 반사 위상 함수 계산
    class SolarPhaseCalculator
    {
    private:
        static double degreesToRadians(
            double degrees
        ) noexcept;

        static double radiansToDegrees(
            double radians
        ) noexcept;

        static void validatePhaseAngle(
            double phaseAngleDeg
        );

        static Vector3 normalizeDirection(
            const Vector3& direction
        );

    public:
        SolarPhaseCalculator() = delete;

        // 동일 좌표계 및 동일 단위의 위치 벡터 사용
        //
        // 위성을 기준으로 태양과 관측자 사이의
        // 각도를 계산한다.
        static double calculatePhaseAngleDeg(
            const Vector3& satellitePosition,
            const Vector3& sunPosition,
            const Vector3& observerPosition
        );

        // TEME 위성 상태와 관측자 정보 사용
        // 근사 ECEF 좌표계에서 위상각 계산
        static double calculatePhaseAngleDeg(
            const SatelliteState& satellite,
            const Observer& observer
        );

        // Lambertian Sphere 위상 함수
        //
        // 입력 범위: 0 ~ 180 degrees
        // 반환 범위: 0 ~ 1
        static double lambertianPhaseFunction(
            double phaseAngleDeg
        );

        // 위상각에 의한 등급 감소 효과
        //
        // 위상 함수가 0이면 양의 무한대 반환
        static double calculatePhaseMagnitudeLoss(
            double phaseAngleDeg
        );
    };
}