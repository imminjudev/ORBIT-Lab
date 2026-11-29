#include "astronomy/TargetVisibilityAnalyzer.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        constexpr double ALTITUDE_EPSILON =
            1.0e-10;

        using Transform =
            CelestialCoordinateTransform;
    }

    bool TargetVisibilityResult::isEligible() const
    {
        return aboveHorizon &&
               meetsMinimumAltitude;
    }

    TargetVisibilityAnalyzer::TargetVisibilityAnalyzer(
        const TargetVisibilityConfig& config
    )
        : config_(config)
    {
        if (!std::isfinite(
                config_.minimumAltitudeDeg
            ) ||
            config_.minimumAltitudeDeg < 0.0 ||
            config_.minimumAltitudeDeg > 90.0)
        {
            throw std::invalid_argument(
                "Invalid minimum target altitude"
            );
        }
    }

    const TargetVisibilityConfig&
    TargetVisibilityAnalyzer::getConfig() const
    {
        return config_;
    }

    TargetVisibilityResult
    TargetVisibilityAnalyzer::analyze(
        const AstronomicalTarget& target,
        double latitudeDeg,
        double longitudeDeg,
        const TimeUtils::TimePoint& time
    ) const
    {
        TargetVisibilityResult result;

        result.targetId = target.getId();

        result.targetName = target.getName();

        result.timestamp = time;

        result.referenceFrame =
            target.getReferenceFrame();

        result.catalogCoordinates =
            target.getCoordinates();

        result.minimumAltitudeDeg =
            config_.minimumAltitudeDeg;

        // ICRS를 J2000 평균 적도 좌표로
        // 근사하여 처리했다는 사실을 기록.
        result.usedICRSApproximation =
            result.referenceFrame ==
                TargetReferenceFrame::ICRS;

        // ====================================
        // 1. 세차 보정
        // ====================================

        result.meanOfDateCoordinates =
            PrecessionCalculator::j2000ToDate(
                result.catalogCoordinates,
                time
            );

        // 서로 다른 기준 좌표축에서 수치적으로
        // 나타난 방향 벡터 차이.
        // 천체 자체가 이동한 각도라는 뜻은 아님.
        result.precessionShiftDeg =
            Transform::angularSeparationDeg(
                result.catalogCoordinates,
                result.meanOfDateCoordinates
            );

        // ====================================
        // 2. 지방 평균 항성시
        // ====================================

        result.sidereal =
            Transform::calculateSiderealTime(
                time,
                longitudeDeg
            );

        // ====================================
        // 3. 지평 좌표 변환
        // ====================================

        result.horizontal =
            Transform::equatorialToHorizontalAtLST(
                result.meanOfDateCoordinates,
                latitudeDeg,
                result.sidereal.localMeanDeg
            );

        // ====================================
        // 4. 기하학적 관측 고도 판정
        // ====================================

        result.aboveHorizon =
            result.horizontal.altitudeDeg >
                ALTITUDE_EPSILON;

        result.meetsMinimumAltitude =
            result.horizontal.altitudeDeg +
                ALTITUDE_EPSILON >=
            config_.minimumAltitudeDeg;

        return result;
    }
}