#include "astronomy/FOVGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 각도 변환
    // ====================================

    double FOVGeometry::degreesToRadians(
        double degrees
    ) noexcept
    {
        return degrees *
            (std::numbers::pi_v<double> / 180.0);
    }

    double FOVGeometry::radiansToDegrees(
        double radians
    ) noexcept
    {
        return radians *
            (180.0 / std::numbers::pi_v<double>);
    }

    // ====================================
    // 2. 방향 벡터 정규화
    // ====================================

    Vector3 FOVGeometry::normalizeDirection(
        const Vector3& direction
    )
    {
        const double x = direction.getX();
        const double y = direction.getY();
        const double z = direction.getZ();

        // NaN 및 무한대 검사
        if (
            !std::isfinite(x) ||
            !std::isfinite(y) ||
            !std::isfinite(z)
        )
        {
            throw std::invalid_argument(
                "Direction vector must be finite."
            );
        }

        // 가장 큰 절댓값을 기준으로 스케일링한다.
        // 매우 크거나 작은 벡터를 정규화할 때
        // 제곱 연산의 overflow 및 underflow를 방지한다.
        const double scale = std::max({
            std::abs(x),
            std::abs(y),
            std::abs(z)
        });

        if (scale == 0.0)
        {
            throw std::invalid_argument(
                "Direction vector must not be zero."
            );
        }

        const double scaledX = x / scale;
        const double scaledY = y / scale;
        const double scaledZ = z / scale;

        const double magnitude = std::hypot(
            scaledX,
            scaledY,
            scaledZ
        );

        return Vector3(
            scaledX / magnitude,
            scaledY / magnitude,
            scaledZ / magnitude
        );
    }

    // ====================================
    // 3. 경계 허용 오차 검사
    // ====================================

    void FOVGeometry::validateTolerance(
        double toleranceDeg
    )
    {
        if (
            !std::isfinite(toleranceDeg) ||
            toleranceDeg < 0.0
        )
        {
            throw std::invalid_argument(
                "Boundary tolerance must be finite "
                "and non-negative."
            );
        }
    }

    double FOVGeometry::calculateEffectiveTolerance(
        const FieldOfView& fieldOfView,
        double toleranceDeg
    )
    {
        validateTolerance(toleranceDeg);

        const double minimumHalfAngleDeg =
            std::min(
                fieldOfView.getHalfWidthDeg(),
                fieldOfView.getHalfHeightDeg()
            );

        // 허용 오차가 최소 반각의 1%를
        // 초과하지 않도록 제한한다.
        const double maximumToleranceDeg =
            minimumHalfAngleDeg * 0.01;

        return std::min(
            toleranceDeg,
            maximumToleranceDeg
        );
    }

    // ====================================
    // 4. 접평면 직교 기저 생성
    // ====================================

    FOVGeometry::TangentBasis
    FOVGeometry::createTangentBasis(
        const TelescopePointing& pointing
    )
    {
        const EquatorialCoordinates& coordinates =
            pointing.getCenterCoordinates();

        // 중심 방향 단위벡터
        const Vector3 center = normalizeDirection(
            pointing.getCenterDirection()
        );

        // 극점에서는 TelescopePointing에서
        // 기준 적경을 0도로 설정한 규약을 사용한다.
        const double rightAscensionRad =
            degreesToRadians(
                coordinates.rightAscensionDeg
            );

        // 적경이 증가하는 방향의 접선 벡터
        const Vector3 east = normalizeDirection(
            Vector3(
                -std::sin(rightAscensionRad),
                 std::cos(rightAscensionRad),
                 0.0
            )
        );

        // 중심 방향과 동쪽 방향의 외적을 사용하여
        // 북쪽 방향 벡터를 계산한다.
        const Vector3 north = normalizeDirection(
            center.cross(east)
        );

        // 위치각: 천구 북쪽에서 동쪽으로 증가
        const double positionAngleRad =
            degreesToRadians(
                pointing.getPositionAngleDeg()
            );

        const double cosine =
            std::cos(positionAngleRad);

        const double sine =
            std::sin(positionAngleRad);

        // 회전된 가로축
        //
        // PA = 0   : East
        // PA = 90  : South
        // PA = 180 : West
        // PA = 270 : North
        const Vector3 xAxis = normalizeDirection(
            east * cosine - north * sine
        );

        // 회전된 세로축
        //
        // PA = 0   : North
        // PA = 90  : East
        // PA = 180 : South
        // PA = 270 : West
        const Vector3 yAxis = normalizeDirection(
            east * sine + north * cosine
        );

        return TangentBasis{
            center,
            east,
            north,
            xAxis,
            yAxis
        };
    }

    // ====================================
    // 5. 포함 상태 판정
    // ====================================

    FOVContainmentStatus FOVGeometry::classify(
        double signedMarginDeg,
        double toleranceDeg,
        bool inFront
    )
    {
        // 망원경의 전방 반구에 있지 않은 방향은
        // 허용 오차와 관계없이 제외한다.
        if (!inFront)
        {
            return FOVContainmentStatus::Outside;
        }

        if (signedMarginDeg > toleranceDeg)
        {
            return FOVContainmentStatus::Inside;
        }

        if (signedMarginDeg < -toleranceDeg)
        {
            return FOVContainmentStatus::Outside;
        }

        // 경계 허용 오차 범위 내
        return FOVContainmentStatus::Boundary;
    }

    // ====================================
    // 6. 방향 벡터 기반 FOV 판정
    // ====================================

    FOVContainmentResult FOVGeometry::evaluate(
        const FieldOfView& fieldOfView,
        const TelescopePointing& pointing,
        const Vector3& direction,
        double toleranceDeg
    )
    {
        // 실제 적용할 경계 허용 오차
        const double effectiveToleranceDeg =
            calculateEffectiveTolerance(
                fieldOfView,
                toleranceDeg
            );

        // 대상 방향을 단위벡터로 변환
        const Vector3 unitDirection =
            normalizeDirection(direction);

        // 망원경 중심 방향 및 회전 좌표축 생성
        const TangentBasis basis =
            createTangentBasis(pointing);

        // 결과 객체 초기화
        FOVContainmentResult result;

        result.shape =
            fieldOfView.getShape();

        result.effectiveToleranceDeg =
            effectiveToleranceDeg;

        // 기존 Step 31의 atan2 기반
        // 구면 각거리 계산을 재사용한다.
        result.angularSeparationDeg =
            CelestialCoordinateTransform::
                angularSeparationDeg(
                    basis.center,
                    unitDirection
                );

        // 대상 방향의 전방 성분
        const double forward =
            basis.center.dot(unitDirection);

        result.forwardDot = std::clamp(
            forward,
            -1.0,
            1.0
        );

        result.inFront = forward > 0.0;

        // 중심 방향을 빼서 접선 성분을 계산한다.
        //
        // 수학적으로 중심 벡터는 각 접선 축에
        // 수직이므로 원래 내적과 동일하다.
        // 중심과 대상 방향이 같을 때 발생할 수 있는
        // 미세한 수치 잔차를 줄이기 위한 처리다.
        const Vector3 relativeDirection =
            unitDirection - basis.center;

        const double xComponent =
            relativeDirection.dot(basis.xAxis);

        const double yComponent =
            relativeDirection.dot(basis.yAxis);

        // ====================================
        // 6-1. 접평면 투영
        // ====================================

        if (result.inFront)
        {
            // Gnomonic Projection
            const double projectedX =
                xComponent / forward;

            const double projectedY =
                yComponent / forward;

            // 전방 반구 경계에 매우 가까울 때
            // 투영값이 유한하지 않으면 저장하지 않는다.
            if (
                std::isfinite(projectedX) &&
                std::isfinite(projectedY)
            )
            {
                FOVProjectedCoordinates projected;

                projected.x = projectedX;
                projected.y = projectedY;

                projected.horizontalOffsetDeg =
                    radiansToDegrees(
                        std::atan2(
                            xComponent,
                            forward
                        )
                    );

                projected.verticalOffsetDeg =
                    radiansToDegrees(
                        std::atan2(
                            yComponent,
                            forward
                        )
                    );

                result.projectedCoordinates =
                    projected;
            }
        }

        // ====================================
        // 6-2. 원형 관측 시야
        // ====================================

        if (fieldOfView.isCircular())
        {
            const double radiusDeg =
                fieldOfView.getRadiusDeg();

            // 양수: 내부
            // 0: 경계
            // 음수: 외부
            result.signedMarginDeg =
                radiusDeg -
                result.angularSeparationDeg;
        }

        // ====================================
        // 6-3. 직사각형 관측 시야
        // ====================================

        else
        {
            // 직접 tan 값이나 투영 좌표를 비교하는 대신
            // atan2를 이용하여 각 축의 편차를 계산한다.
            //
            // forward > 0인 경우 접평면 판정과
            // 수학적으로 동일한 결과를 얻는다.
            const double horizontalAngleDeg =
                radiansToDegrees(
                    std::atan2(
                        std::abs(xComponent),
                        forward
                    )
                );

            const double verticalAngleDeg =
                radiansToDegrees(
                    std::atan2(
                        std::abs(yComponent),
                        forward
                    )
                );

            const double horizontalMarginDeg =
                fieldOfView.getHalfWidthDeg() -
                horizontalAngleDeg;

            const double verticalMarginDeg =
                fieldOfView.getHalfHeightDeg() -
                verticalAngleDeg;

            // 두 축 모두 시야 범위를 만족해야 한다.
            // 더 작은 여유각을 최종 판정에 사용한다.
            result.signedMarginDeg = std::min(
                horizontalMarginDeg,
                verticalMarginDeg
            );
        }

        // ====================================
        // 6-4. 최종 포함 여부 판정
        // ====================================

        result.status = classify(
            result.signedMarginDeg,
            effectiveToleranceDeg,
            result.inFront
        );

        return result;
    }

    // ====================================
    // 7. 적도 좌표 기반 FOV 판정
    // ====================================

    FOVContainmentResult FOVGeometry::evaluate(
        const FieldOfView& fieldOfView,
        const TelescopePointing& pointing,
        const EquatorialCoordinates& coordinates,
        double toleranceDeg
    )
    {
        const Vector3 direction =
            CelestialCoordinateTransform::
                equatorialToUnitVector(coordinates);

        return evaluate(
            fieldOfView,
            pointing,
            direction,
            toleranceDeg
        );
    }

    // ====================================
    // 8. 방향 벡터 기반 포함 여부
    // ====================================

    bool FOVGeometry::contains(
        const FieldOfView& fieldOfView,
        const TelescopePointing& pointing,
        const Vector3& direction,
        double toleranceDeg
    )
    {
        return evaluate(
            fieldOfView,
            pointing,
            direction,
            toleranceDeg
        ).isContained();
    }

    // ====================================
    // 9. 적도 좌표 기반 포함 여부
    // ====================================

    bool FOVGeometry::contains(
        const FieldOfView& fieldOfView,
        const TelescopePointing& pointing,
        const EquatorialCoordinates& coordinates,
        double toleranceDeg
    )
    {
        return evaluate(
            fieldOfView,
            pointing,
            coordinates,
            toleranceDeg
        ).isContained();
    }
}