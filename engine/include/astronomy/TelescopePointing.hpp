#pragma once

#include "astronomy/CelestialCoordinates.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"
#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

namespace orbit
{
    // 망원경이 바라보는 중심 방향과 위치각을 관리한다.
    class TelescopePointing
    {
    private:
        // 관측 시점 기준 평균 적도 좌표
        // Mean Equatorial Coordinates of Date
        EquatorialCoordinates centerCoordinates_;

        // 천구 북쪽에서 동쪽으로 증가하는 위치각
        // 단위: degrees
        double positionAngleDeg_;

        static EquatorialCoordinates validateCenter(
            const EquatorialCoordinates& coordinates
        );

        static double validatePositionAngle(
            double positionAngleDeg
        );

    public:
        // 직접 중심 방향과 위치각 설정
        TelescopePointing(
            const EquatorialCoordinates& meanOfDateCoordinates,
            double positionAngleDeg = 0.0
        );

        // 기존 천체 관측 분석 결과를 이용한 방향 설정
        static TelescopePointing fromVisibility(
            const TargetVisibilityResult& result,
            double positionAngleDeg = 0.0
        );

        // 특정 시점의 천체 추적 방향 계산
        static TelescopePointing trackTarget(
            const AstronomicalTarget& target,
            double latitudeDeg,
            double longitudeDeg,
            const TimeUtils::TimePoint& time,
            const TargetVisibilityAnalyzer& analyzer,
            double positionAngleDeg = 0.0
        );

        const EquatorialCoordinates&
        getCenterCoordinates() const noexcept;

        double getPositionAngleDeg() const noexcept;

        // 적도 좌표계 기준 중심 방향 단위벡터
        Vector3 getCenterDirection() const;

        // 지방 평균 항성시 기준 지평 좌표 계산
        HorizontalCoordinates getHorizontalCenterAtLST(
            double latitudeDeg,
            double localSiderealDeg
        ) const;

        // UTC 시각 기준 지평 좌표 계산
        HorizontalCoordinates getHorizontalCenter(
            double latitudeDeg,
            double longitudeDeg,
            const TimeUtils::TimePoint& time
        ) const;
    };
}