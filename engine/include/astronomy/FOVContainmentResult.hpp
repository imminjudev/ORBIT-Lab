#pragma once

#include <optional>

#include "astronomy/FieldOfView.hpp"

namespace orbit
{
    // 관측 시야에 대한 방향의 상대적 위치
    enum class FOVContainmentStatus
    {
        Inside,
        Boundary,
        Outside
    };

    // 회전된 망원경 접평면 좌표
    struct FOVProjectedCoordinates
    {
        // Gnomonic Projection 결과 (무차원)
        double x{0.0};
        double y{0.0};

        // 각 축에 대한 각도 편차 (degrees)
        double horizontalOffsetDeg{0.0};
        double verticalOffsetDeg{0.0};
    };

    // 망원경 관측 시야 포함 판정 결과
    struct FOVContainmentResult
    {
        FOVShape shape{FOVShape::Circular};

        FOVContainmentStatus status{
            FOVContainmentStatus::Outside
        };

        // 중심 방향과 대상 방향 사이의 구면 각거리
        double angularSeparationDeg{0.0};

        // 대상 방향과 중심 방향의 내적
        double forwardDot{0.0};

        // 대상이 중심 방향의 전방 반구에 있는지 여부
        bool inFront{false};

        // 접평면 투영은 전방 반구에서만 정의한다.
        // 투영할 수 없는 경우 std::nullopt를 저장한다.
        std::optional<FOVProjectedCoordinates>
            projectedCoordinates;

        // 시야 경계까지의 부호 있는 판정 여유각
        //
        // 양수: 내부 방향
        // 0: 수학적 경계
        // 음수: 외부 방향
        //
        // 직사각형에서는 실제 최단 구면 거리가 아닌
        // 각 축의 판정 여유각 중 최솟값을 의미한다.
        double signedMarginDeg{0.0};

        // 실제 판정에 적용한 경계 허용 오차
        double effectiveToleranceDeg{0.0};

        bool isInside() const noexcept
        {
            return status ==
                FOVContainmentStatus::Inside;
        }

        bool isBoundary() const noexcept
        {
            return status ==
                FOVContainmentStatus::Boundary;
        }

        bool isOutside() const noexcept
        {
            return status ==
                FOVContainmentStatus::Outside;
        }

        // 경계를 포함한 관측 시야 포함 여부
        bool isContained() const noexcept
        {
            return isInside() || isBoundary();
        }
    };
}