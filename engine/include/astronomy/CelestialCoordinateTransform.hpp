#pragma once

#include "astronomy/CelestialCoordinates.hpp"

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

namespace orbit
{
    class CelestialCoordinateTransform
    {
    private:
        static void validateLatitude(
            double latitudeDeg
        );

        static void validateLongitude(
            double longitudeDeg
        );

        static void validateEquatorial(
            const EquatorialCoordinates& coordinates
        );

        static void validateHorizontal(
            const HorizontalCoordinates& coordinates
        );

        static Vector3 unitDirection(
            const Vector3& direction
        );

    public:
        // ====================================
        // 각도 처리
        // ====================================

        static double normalizeDegrees(
            double degrees
        );

        static double normalizeSignedDegrees(
            double degrees
        );

        static double hoursToDegrees(
            double hours
        );

        static double degreesToHours(
            double degrees
        );

        // ====================================
        // 항성시 및 시간각
        // ====================================

        static double greenwichMeanSiderealTime(
            const TimeUtils::TimePoint& time
        );

        static SiderealTime calculateSiderealTime(
            const TimeUtils::TimePoint& time,
            double longitudeDeg
        );

        static double hourAngle(
            double localSiderealDeg,
            double rightAscensionDeg
        );

        // ====================================
        // 적도 좌표와 방향 벡터 변환
        // ====================================

        static Vector3 equatorialToUnitVector(
            const EquatorialCoordinates& coordinates
        );

        static EquatorialCoordinates
        unitVectorToEquatorial(
            const Vector3& direction
        );

        // ====================================
        // 지평 좌표와 ENU 방향 벡터 변환
        // ====================================

        static Vector3 horizontalToENU(
            const HorizontalCoordinates& coordinates
        );

        static HorizontalCoordinates
        enuToHorizontal(
            const Vector3& direction
        );

        // ====================================
        // 항성시 기반 좌표 변환
        // ====================================

        static HorizontalCoordinates
        equatorialToHorizontalAtLST(
            const EquatorialCoordinates& coordinates,
            double latitudeDeg,
            double localSiderealDeg
        );

        static EquatorialCoordinates
        horizontalToEquatorialAtLST(
            const HorizontalCoordinates& coordinates,
            double latitudeDeg,
            double localSiderealDeg
        );

        // ====================================
        // UTC 시각 기반 좌표 변환
        // ====================================

        static HorizontalCoordinates
        equatorialToHorizontal(
            const EquatorialCoordinates& coordinates,
            double latitudeDeg,
            double longitudeDeg,
            const TimeUtils::TimePoint& time
        );

        static EquatorialCoordinates
        horizontalToEquatorial(
            const HorizontalCoordinates& coordinates,
            double latitudeDeg,
            double longitudeDeg,
            const TimeUtils::TimePoint& time
        );

        // ====================================
        // 두 방향 사이의 각거리
        // ====================================

        static double angularSeparationDeg(
            const Vector3& first,
            const Vector3& second
        );

        static double angularSeparationDeg(
            const EquatorialCoordinates& first,
            const EquatorialCoordinates& second
        );

        static double angularSeparationDeg(
            const HorizontalCoordinates& first,
            const HorizontalCoordinates& second
        );
    };
}