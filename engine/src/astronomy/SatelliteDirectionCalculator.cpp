#include "astronomy/SatelliteDirectionCalculator.hpp"

#include "astronomy/CelestialCoordinateTransform.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 각도 변환
    // ====================================

    double
    SatelliteDirectionCalculator::degreesToRadians(
        double degrees
    ) noexcept
    {
        return degrees *
            (
                std::numbers::pi_v<double> /
                180.0
            );
    }

    // ====================================
    // 2. 벡터 유효성 검사
    // ====================================

    void SatelliteDirectionCalculator::
        validateFiniteVector(
            const Vector3& vector
        )
    {
        if (
            !std::isfinite(vector.getX()) ||
            !std::isfinite(vector.getY()) ||
            !std::isfinite(vector.getZ())
        )
        {
            throw std::invalid_argument(
                "Satellite direction vector "
                "must contain finite values."
            );
        }
    }

    // ====================================
    // 3. ENU -> Mean-of-Date 방향 변환
    // ====================================

    Vector3 SatelliteDirectionCalculator::
        enuToMeanOfDateDirection(
            const Vector3& enuUnitDirection,
            double latitudeDeg,
            double localSiderealDeg
        )
    {
        validateFiniteVector(
            enuUnitDirection
        );

        // 관측자 위도
        const double latitudeRad =
            degreesToRadians(latitudeDeg);

        // 지방 평균 항성시
        const double siderealRad =
            degreesToRadians(localSiderealDeg);

        const double sinLat =
            std::sin(latitudeRad);

        const double cosLat =
            std::cos(latitudeRad);

        const double sinLST =
            std::sin(siderealRad);

        const double cosLST =
            std::cos(siderealRad);

        // ====================================
        // 3-1. 관측자 기준 기저 벡터
        // ====================================

        // 적도 좌표계에서 표현한 East 방향
        const Vector3 east(
            -sinLST,
             cosLST,
             0.0
        );

        // 적도 좌표계에서 표현한 North 방향
        const Vector3 north(
            -sinLat * cosLST,
            -sinLat * sinLST,
             cosLat
        );

        // 적도 좌표계에서 표현한 Up 방향
        const Vector3 up(
            cosLat * cosLST,
            cosLat * sinLST,
            sinLat
        );

        // ====================================
        // 3-2. 방향 벡터의 선형 결합
        // ====================================

        const Vector3 direction =
            east * enuUnitDirection.getX() +
            north * enuUnitDirection.getY() +
            up * enuUnitDirection.getZ();

        validateFiniteVector(direction);

        // ====================================
        // 3-3. 방향 벡터 정규화
        // ====================================

        const double magnitude =
            std::hypot(
                direction.getX(),
                direction.getY(),
                direction.getZ()
            );

        if (
            !std::isfinite(magnitude) ||
            magnitude <= 0.0
        )
        {
            throw std::runtime_error(
                "Invalid mean-of-date "
                "direction magnitude."
            );
        }

        return Vector3(
            direction.getX() / magnitude,
            direction.getY() / magnitude,
            direction.getZ() / magnitude
        );
    }

    // ====================================
    // 4. SGP4 기반 위성 방향 계산
    // ====================================

    SatelliteDirection
    SatelliteDirectionCalculator::calculate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const TimeUtils::TimePoint& time
    )
    {
        // 초기화되지 않은 전파기 사용 방지
        if (!propagator.isInitialized())
        {
            throw std::invalid_argument(
                "SGP4 propagator is not initialized."
            );
        }

        // 해당 시점의 TEME 상태 계산
        const SatelliteState temeState =
            propagator.propagate(time);

        return calculate(
            temeState,
            observer
        );
    }

    // ====================================
    // 5. TEME 상태 기반 방향 계산
    // ====================================

    SatelliteDirection
    SatelliteDirectionCalculator::calculate(
        const SatelliteState& temeState,
        const Observer& observer
    )
    {
        // 잘못된 위성 상태 입력 방지
        validateFiniteVector(
            temeState.position
        );

        validateFiniteVector(
            temeState.velocity
        );

        // 기존 Phase 1 좌표 변환 재사용
        //
        // TEME -> Earth-fixed
        //
        // 현재 구현은 GMST 기반 회전이며
        // 극운동 보정은 포함하지 않는다.
        const EarthFixedState earthFixedState =
            CoordinateTransform::temeToECEF(
                temeState
            );

        return calculateFromECEF(
            earthFixedState,
            observer
        );
    }

    // ====================================
    // 6. ECEF 상태 기반 방향 계산
    // ====================================

    SatelliteDirection
    SatelliteDirectionCalculator::
        calculateFromECEF(
            const EarthFixedState& earthFixedState,
            const Observer& observer
        )
    {
        validateFiniteVector(
            earthFixedState.position
        );

        // ====================================
        // 6-1. 관측자 정보
        // ====================================

        const auto& location =
            observer.getLocation();

        // ====================================
        // 6-2. ECEF -> Observer-relative ENU
        // ====================================

        // 기존 CoordinateTransform 내부에서
        // 위성 위치에서 관측자 위치를 빼고
        // ENU 좌표계로 변환한다.
        const Vector3 enuPositionKm =
            CoordinateTransform::ecefToENU(
                earthFixedState.position,
                location
            );

        validateFiniteVector(
            enuPositionKm
        );

        // ====================================
        // 6-3. 관측자와 위성 사이의 거리
        // ====================================

        const double rangeKm =
            std::hypot(
                enuPositionKm.getX(),
                enuPositionKm.getY(),
                enuPositionKm.getZ()
            );

        if (
            !std::isfinite(rangeKm) ||
            rangeKm <= 0.0
        )
        {
            throw std::invalid_argument(
                "Satellite observation range "
                "must be finite and positive."
            );
        }

        // ====================================
        // 6-4. ENU 방향 단위벡터
        // ====================================

        const Vector3 enuUnitDirection(
            enuPositionKm.getX() / rangeKm,
            enuPositionKm.getY() / rangeKm,
            enuPositionKm.getZ() / rangeKm
        );

        // ====================================
        // 6-5. 지평 좌표 계산
        // ====================================

        const HorizontalCoordinates horizontal =
            CelestialCoordinateTransform::
                enuToHorizontal(
                    enuUnitDirection
                );

        // ====================================
        // 6-6. 항성시 계산
        // ====================================

        const SiderealTime sidereal =
            CelestialCoordinateTransform::
                calculateSiderealTime(
                    earthFixedState.timestamp,
                    location.longitude
                );

        // ====================================
        // 6-7. 평균 적도 방향 벡터 계산
        // ====================================

        const Vector3 meanOfDateUnitDirection =
            enuToMeanOfDateDirection(
                enuUnitDirection,
                location.latitude,
                sidereal.localMeanDeg
            );

        // ====================================
        // 6-8. 평균 적도 좌표 계산
        // ====================================

        const EquatorialCoordinates
            meanOfDateCoordinates =
                CelestialCoordinateTransform::
                    unitVectorToEquatorial(
                        meanOfDateUnitDirection
                    );

        // ====================================
        // 6-9. 결과 객체 생성
        // ====================================

        SatelliteDirection result;

        result.noradId =
            earthFixedState.noradId;

        result.timestamp =
            earthFixedState.timestamp;

        result.enuPositionKm =
            enuPositionKm;

        result.enuUnitDirection =
            enuUnitDirection;

        result.rangeKm =
            rangeKm;

        result.horizontal =
            horizontal;

        result.meanOfDateCoordinates =
            meanOfDateCoordinates;

        result.meanOfDateUnitDirection =
            meanOfDateUnitDirection;

        result.sidereal =
            sidereal;

        result.usedApproximateFrameTransform =
            true;

        return result;
    }
}