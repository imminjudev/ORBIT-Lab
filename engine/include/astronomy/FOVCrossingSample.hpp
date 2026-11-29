#pragma once

#include <algorithm>

#include "core/TimeUtils.hpp"

#include "astronomy/SatelliteDirection.hpp"
#include "astronomy/FOVContainmentResult.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"

namespace orbit
{
    // 특정 시점의 위성 관측 및
    // 망원경 시야 포함 판정 결과
    struct FOVCrossingSample
    {
        // ====================================
        // 1. 위성 관측 정보
        // ====================================

        SatelliteDirection satelliteDirection;

        // ====================================
        // 2. 천체 관측 정보
        // ====================================

        TargetVisibilityResult targetVisibility;

        // ====================================
        // 3. FOV 포함 판정
        // ====================================

        FOVContainmentResult containment;

        // ====================================
        // 4. 관측 조건
        // ====================================

        double minimumSatelliteAltitudeDeg{0.0};

        // ====================================
        // 5. 기본 Getter
        // ====================================

        const TimeUtils::TimePoint&
        getTimestamp() const noexcept
        {
            return satelliteDirection.timestamp;
        }

        int getNoradId() const noexcept
        {
            return satelliteDirection.noradId;
        }

        double getRangeKm() const noexcept
        {
            return satelliteDirection.rangeKm;
        }

        double getAngularSeparationDeg()
            const noexcept
        {
            return containment.angularSeparationDeg;
        }

        // ====================================
        // 6. 개별 관측 조건
        // ====================================

        // 위성이 기하학적 지평선 위에 있는가?
        bool isSatelliteAboveHorizon()
            const noexcept
        {
            return
                satelliteDirection.isAboveHorizon();
        }

        // 위성이 최소 관측 고도를 충족하는가?
        bool meetsSatelliteMinimumAltitude()
            const noexcept
        {
            return
                satelliteDirection.horizontal.altitudeDeg
                >= minimumSatelliteAltitudeDeg;
        }

        // 천체가 관측 조건을 만족하는가?
        bool isTargetEligible() const
        {
            return targetVisibility.isEligible();
        }

        // 위성이 망원경 시야 내부 또는
        // 시야 경계에 존재하는가?
        bool isInsideFOV() const noexcept
        {
            return containment.isContained();
        }

        // ====================================
        // 7. 최종 통과 판정
        // ====================================

        bool isCrossingCandidate() const
        {
            return
                isSatelliteAboveHorizon() &&
                meetsSatelliteMinimumAltitude() &&
                isTargetEligible() &&
                isInsideFOV();
        }

        // ====================================
        // 8. FOV 경계 여유각
        // ====================================

        double getFOVMarginDeg() const noexcept
        {
            return containment.signedMarginDeg;
        }

        // ====================================
        // 9. 위성 고도 여유각
        // ====================================

        double getSatelliteAltitudeMarginDeg()
            const noexcept
        {
            return
                satelliteDirection.horizontal.altitudeDeg
                - minimumSatelliteAltitudeDeg;
        }

        // ====================================
        // 10. 천체 고도 여유각
        // ====================================

        double getTargetAltitudeMarginDeg()
            const noexcept
        {
            return
                targetVisibility.horizontal.altitudeDeg
                - targetVisibility.minimumAltitudeDeg;
        }

        // ====================================
        // 11. 전방 반구 여유각
        // ====================================

        double getForwardMarginDeg()
            const noexcept
        {
            return
                90.0 -
                containment.angularSeparationDeg;
        }

        // ====================================
        // 12. 통합 탐색 여유각
        // ====================================

        // FOV 경계, 전방 반구, 위성 고도,
        // 천체 고도 조건 중 가장 작은 여유각.
        //
        // 정밀 탐색 및 분석 결과 진단에 사용한다.
        //
        // 단, 정확히 0인 지평선에서는
        // 엄격한 지평선 조건이 적용되므로
        // 최종 포함 여부는 반드시
        // isCrossingCandidate()로 확인한다.
        double getDetectionMarginDeg()
            const noexcept
        {
            const double fovMargin =
                containment.signedMarginDeg +
                containment.effectiveToleranceDeg;

            const double satelliteAltitudeMargin =
                getSatelliteAltitudeMarginDeg();

            const double targetAltitudeMargin =
                getTargetAltitudeMarginDeg();

            const double forwardMargin =
                getForwardMarginDeg();

            return std::min({
                fovMargin,
                satelliteAltitudeMargin,
                targetAltitudeMargin,
                forwardMargin,
                satelliteDirection.horizontal.altitudeDeg,
                targetVisibility.horizontal.altitudeDeg
            });
        }

        // ====================================
        // 13. 근사 좌표 변환 사용 여부
        // ====================================

        bool usesApproximateFrameTransform()
            const noexcept
        {
            return
                satelliteDirection
                    .usedApproximateFrameTransform;
        }
    };
}