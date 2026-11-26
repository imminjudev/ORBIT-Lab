
#include "astronomy/EclipseCalculator.hpp"
#include "core/Constants.hpp"

#include <cmath>
#include <algorithm>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        constexpr double EARTH_RADIUS =
            constants::WGS84_A;

        constexpr double SUN_RADIUS =
            695700.0;
    }

    // 두 원의 중첩 면적 계산
    double EclipseCalculator::calculateOverlapArea(
        double radius1,
        double radius2,
        double separation
    )
    {
        const double r1 = radius1;
        const double r2 = radius2;
        const double d = separation;

        // 두 원이 겹치지 않는 경우
        if (d >= r1 + r2)
        {
            return 0.0;
        }

        // 작은 원이 큰 원에 완전히 포함
        if (d <= std::abs(r1 - r2))
        {
            const double radius =
                std::min(r1, r2);

            return constants::PI
                * radius * radius;
        }

        // 부분적으로 중첩된 두 원
        const double r1Squared = r1 * r1;
        const double r2Squared = r2 * r2;
        const double dSquared = d * d;

        const double cosine1 =
            std::clamp(
                (dSquared + r1Squared - r2Squared)
                / (2.0 * d * r1),
                -1.0,
                1.0
            );

        const double cosine2 =
            std::clamp(
                (dSquared + r2Squared - r1Squared)
                / (2.0 * d * r2),
                -1.0,
                1.0
            );

        const double sector1 =
            r1Squared * std::acos(cosine1);

        const double sector2 =
            r2Squared * std::acos(cosine2);

        const double radicand =
            (-d + r1 + r2)
            * (d + r1 - r2)
            * (d - r1 + r2)
            * (d + r1 + r2);

        const double triangle =
            0.5 * std::sqrt(
                std::max(0.0, radicand)
            );

        return std::max(
            0.0,
            sector1 + sector2 - triangle
        );
    }

    // 위성 상태와 태양 상태를 이용한 계산
    EclipseState EclipseCalculator::calculate(
        const SatelliteState& satellite,
        const SolarPosition& sun
    )
    {
        // 동일 시각의 데이터인지 검증
        if (satellite.timestamp != sun.timestamp)
        {
            throw std::invalid_argument(
                "Satellite and solar timestamps differ"
            );
        }

        // 태양의 근사 평균 적도 좌표와 TEME를
        // 동일 방향의 좌표계로 근사한다.
        return calculate(
            satellite.position,
            sun.equatorialPosition,
            satellite.timestamp
        );
    }

    // 위치 벡터를 이용한 조명 상태 계산
    EclipseState EclipseCalculator::calculate(
        const Vector3& satellitePosition,
        const Vector3& sunPosition,
        const TimeUtils::TimePoint& time
    )
    {
        // 위성 -> 지구
        const Vector3 satelliteToEarth =
            Vector3(0.0, 0.0, 0.0)
            - satellitePosition;

        // 위성 -> 태양
        const Vector3 satelliteToSun =
            sunPosition - satellitePosition;

        const double earthDistance =
            satelliteToEarth.magnitude();

        const double sunDistance =
            satelliteToSun.magnitude();

        // 입력 데이터 검증
        if (!std::isfinite(earthDistance) ||
            !std::isfinite(sunDistance) ||
            earthDistance <= EARTH_RADIUS ||
            sunDistance <= SUN_RADIUS)
        {
            throw std::invalid_argument(
                "Invalid eclipse geometry"
            );
        }

        // 지구 방향 단위 벡터
        const Vector3 earthDirection =
            satelliteToEarth.normalized();

        // 태양 방향 단위 벡터
        const Vector3 sunDirection =
            satelliteToSun.normalized();

        // 지구 겉보기 각반경 (radians)
        const double earthRadius =
            std::asin(
                std::clamp(
                    EARTH_RADIUS / earthDistance,
                    0.0,
                    1.0
                )
            );

        // 태양 겉보기 각반경 (radians)
        const double sunRadius =
            std::asin(
                std::clamp(
                    SUN_RADIUS / sunDistance,
                    0.0,
                    1.0
                )
            );

        // 두 천체 방향 벡터의 내적
        const double cosine =
            std::clamp(
                earthDirection.dot(sunDirection),
                -1.0,
                1.0
            );

        // 두 천체 방향 벡터의 외적 크기
        const double sine =
            earthDirection.cross(sunDirection)
                          .magnitude();

        // 지구와 태양 중심 사이의 각거리
        const double separation =
            std::atan2(sine, cosine);

        EclipseState result;

        result.timestamp = time;

        result.earthAngularRadius =
            earthRadius
            * constants::RAD_TO_DEG;

        result.sunAngularRadius =
            sunRadius
            * constants::RAD_TO_DEG;

        result.angularSeparation =
            separation
            * constants::RAD_TO_DEG;

        // 태양 전체 면적 (근사 원반)
        const double sunArea =
            constants::PI
            * sunRadius * sunRadius;

        // 지구가 태양보다 멀리 있는 경우:
        // 지구가 태양을 가리지 않음
        if (earthDistance >= sunDistance)
        {
            result.type = EclipseType::Sunlit;
            result.illuminationFraction = 1.0;

            return result;
        }

        // 1. Sunlit
        if (separation >=
            earthRadius + sunRadius)
        {
            result.type =
                EclipseType::Sunlit;

            result.illuminationFraction =
                1.0;
        }

        // 2. Umbra
        else if (earthRadius >=
                 separation + sunRadius)
        {
            result.type =
                EclipseType::Umbra;

            result.illuminationFraction =
                0.0;
        }

        // 3. Antumbra
        else if (sunRadius >=
                 separation + earthRadius)
        {
            result.type =
                EclipseType::Antumbra;

            const double earthArea =
                constants::PI
                * earthRadius * earthRadius;

            result.illuminationFraction =
                std::clamp(
                    1.0 - earthArea / sunArea,
                    0.0,
                    1.0
                );
        }

        // 4. Penumbra
        else
        {
            result.type =
                EclipseType::Penumbra;

            const double overlapArea =
                calculateOverlapArea(
                    earthRadius,
                    sunRadius,
                    separation
                );

            result.illuminationFraction =
                std::clamp(
                    1.0 - overlapArea / sunArea,
                    0.0,
                    1.0
                );
        }

        return result;
    }

    // 조명 상태 문자열 변환
    std::string EclipseCalculator::typeToString(
        EclipseType type
    )
    {
        switch (type)
        {
        case EclipseType::Sunlit:
            return "Sunlit";

        case EclipseType::Penumbra:
            return "Penumbra";

        case EclipseType::Umbra:
            return "Umbra";

        case EclipseType::Antumbra:
            return "Antumbra";

        default:
            throw std::invalid_argument(
                "Unknown eclipse type"
            );
        }
    }
}
