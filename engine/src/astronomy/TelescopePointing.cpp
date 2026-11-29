#include "astronomy/TelescopePointing.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 생성자
    // ====================================

    TelescopePointing::TelescopePointing(
        const EquatorialCoordinates& meanOfDateCoordinates,
        double positionAngleDeg
    )
        : centerCoordinates_(
              validateCenter(meanOfDateCoordinates)
          ),
          positionAngleDeg_(
              validatePositionAngle(positionAngleDeg)
          )
    {
    }

    // ====================================
    // 2. 중심 방향 유효성 검사
    // ====================================

    EquatorialCoordinates
    TelescopePointing::validateCenter(
        const EquatorialCoordinates& coordinates
    )
    {
        if (
            !std::isfinite(coordinates.rightAscensionDeg) ||
            !std::isfinite(coordinates.declinationDeg)
        )
        {
            throw std::invalid_argument(
                "Pointing coordinates must be finite."
            );
        }

        if (
            coordinates.declinationDeg < -90.0 ||
            coordinates.declinationDeg > 90.0
        )
        {
            throw std::invalid_argument(
                "Declination must be between "
                "-90 and 90 degrees."
            );
        }

        EquatorialCoordinates result = coordinates;

        // 정확한 천구 극점에서는 적경이 정의되지 않는다.
        // 일관된 접평면 방향을 위해 기준 적경을 0도로 설정한다.
        if (
            result.declinationDeg == 90.0 ||
            result.declinationDeg == -90.0
        )
        {
            result.rightAscensionDeg = 0.0;
            result.rightAscensionDefined = false;
        }
        else
        {
            // 극점이 아닌 방향에는 적경이 필요하다.
            if (!result.rightAscensionDefined)
            {
                throw std::invalid_argument(
                    "Right ascension must be defined "
                    "outside the celestial poles."
                );
            }

            result.rightAscensionDeg =
                CelestialCoordinateTransform::normalizeDegrees(
                    result.rightAscensionDeg
                );
        }

        return result;
    }

    // ====================================
    // 3. 위치각 유효성 검사
    // ====================================

    double TelescopePointing::validatePositionAngle(
        double positionAngleDeg
    )
    {
        if (!std::isfinite(positionAngleDeg))
        {
            throw std::invalid_argument(
                "Position angle must be finite."
            );
        }

        // 위치각을 [0, 360) 범위로 정규화한다.
        return
            CelestialCoordinateTransform::normalizeDegrees(
                positionAngleDeg
            );
    }

    // ====================================
    // 4. 기존 천체 관측 분석 결과 연동
    // ====================================

    TelescopePointing TelescopePointing::fromVisibility(
        const TargetVisibilityResult& result,
        double positionAngleDeg
    )
    {
        // 카탈로그 원본 좌표가 아닌
        // 관측 시점 기준 세차 보정 좌표를 사용한다.
        return TelescopePointing(
            result.meanOfDateCoordinates,
            positionAngleDeg
        );
    }

    // ====================================
    // 5. 천체 추적 방향 계산
    // ====================================

    TelescopePointing TelescopePointing::trackTarget(
        const AstronomicalTarget& target,
        double latitudeDeg,
        double longitudeDeg,
        const TimeUtils::TimePoint& time,
        const TargetVisibilityAnalyzer& analyzer,
        double positionAngleDeg
    )
    {
        // Step 32에서 구현한 천체 관측 분석기를 재사용한다.
        const TargetVisibilityResult result =
            analyzer.analyze(
                target,
                latitudeDeg,
                longitudeDeg,
                time
            );

        // 관측 가능 여부와 방향 계산은 분리한다.
        // 지평선 아래의 천체 방향도 표현할 수 있다.
        return fromVisibility(
            result,
            positionAngleDeg
        );
    }

    // ====================================
    // 6. Getter
    // ====================================

    const EquatorialCoordinates&
    TelescopePointing::getCenterCoordinates() const noexcept
    {
        return centerCoordinates_;
    }

    double
    TelescopePointing::getPositionAngleDeg() const noexcept
    {
        return positionAngleDeg_;
    }

    // ====================================
    // 7. 중심 방향 단위벡터
    // ====================================

    Vector3 TelescopePointing::getCenterDirection() const
    {
        return
            CelestialCoordinateTransform::equatorialToUnitVector(
                centerCoordinates_
            );
    }

    // ====================================
    // 8. 항성시 기반 지평 좌표 변환
    // ====================================

    HorizontalCoordinates
    TelescopePointing::getHorizontalCenterAtLST(
        double latitudeDeg,
        double localSiderealDeg
    ) const
    {
        return
            CelestialCoordinateTransform::equatorialToHorizontalAtLST(
                centerCoordinates_,
                latitudeDeg,
                localSiderealDeg
            );
    }

    // ====================================
    // 9. UTC 시각 기반 지평 좌표 변환
    // ====================================

    HorizontalCoordinates
    TelescopePointing::getHorizontalCenter(
        double latitudeDeg,
        double longitudeDeg,
        const TimeUtils::TimePoint& time
    ) const
    {
        return
            CelestialCoordinateTransform::equatorialToHorizontal(
                centerCoordinates_,
                latitudeDeg,
                longitudeDeg,
                time
            );
    }
}