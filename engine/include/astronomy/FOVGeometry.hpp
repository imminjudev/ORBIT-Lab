#pragma once

#include "astronomy/FieldOfView.hpp"
#include "astronomy/TelescopePointing.hpp"
#include "astronomy/FOVContainmentResult.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include "core/Vector3.hpp"

namespace orbit
{
    class FOVGeometry
    {
    private:
        // 망원경 중심 방향을 기준으로 구성한
        // 3차원 접평면 직교 기저
        struct TangentBasis
        {
            Vector3 center;
            Vector3 east;
            Vector3 north;

            // 위치각이 적용된 망원경 화면의 좌표축
            Vector3 xAxis;
            Vector3 yAxis;
        };

        static double degreesToRadians(
            double degrees
        ) noexcept;

        static double radiansToDegrees(
            double radians
        ) noexcept;

        // 방향 벡터 유효성 검사 및 정규화
        static Vector3 normalizeDirection(
            const Vector3& direction
        );

        // 경계 허용 오차 유효성 검사
        static void validateTolerance(
            double toleranceDeg
        );

        // 지나치게 좁은 시야에서 허용 오차가
        // 시야 자체보다 커지는 것을 방지한다.
        static double calculateEffectiveTolerance(
            const FieldOfView& fieldOfView,
            double toleranceDeg
        );

        // 중심 방향 및 접평면 좌표축 계산
        static TangentBasis createTangentBasis(
            const TelescopePointing& pointing
        );

        // 부호 있는 여유각을 이용한 포함 판정
        static FOVContainmentStatus classify(
            double signedMarginDeg,
            double toleranceDeg,
            bool inFront
        );

    public:
        FOVGeometry() = delete;

        // 기본 경계 허용 오차 (degrees)
        static constexpr double
            DEFAULT_BOUNDARY_TOLERANCE_DEG = 1.0e-10;

        // 관측 시점 평균 적도 좌표계의
        // 방향 벡터를 이용한 포함 판정
        //
        // pointing과 direction은 반드시
        // 동일한 좌표계와 기준 시점을 사용해야 한다.
        static FOVContainmentResult evaluate(
            const FieldOfView& fieldOfView,
            const TelescopePointing& pointing,
            const Vector3& direction,
            double toleranceDeg =
                DEFAULT_BOUNDARY_TOLERANCE_DEG
        );

        // 관측 시점 평균 적도 좌표를 이용한 포함 판정
        static FOVContainmentResult evaluate(
            const FieldOfView& fieldOfView,
            const TelescopePointing& pointing,
            const EquatorialCoordinates& coordinates,
            double toleranceDeg =
                DEFAULT_BOUNDARY_TOLERANCE_DEG
        );

        // 포함 여부만 필요한 경우 사용하는 편의 함수
        static bool contains(
            const FieldOfView& fieldOfView,
            const TelescopePointing& pointing,
            const Vector3& direction,
            double toleranceDeg =
                DEFAULT_BOUNDARY_TOLERANCE_DEG
        );

        static bool contains(
            const FieldOfView& fieldOfView,
            const TelescopePointing& pointing,
            const EquatorialCoordinates& coordinates,
            double toleranceDeg =
                DEFAULT_BOUNDARY_TOLERANCE_DEG
        );
    };
}