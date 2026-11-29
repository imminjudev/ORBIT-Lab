#pragma once

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

#include "astronomy/CelestialCoordinates.hpp"

namespace orbit
{
    // 특정 시점에서 관측자가 바라보는
    // 인공위성의 방향 및 거리 정보
    struct SatelliteDirection
    {
        // 위성 식별번호
        int noradId{0};

        // 방향 계산 시각
        TimeUtils::TimePoint timestamp{};

        // ====================================
        // 1. 관측자 기준 상대 위치
        // ====================================

        // East, North, Up 상대 위치 벡터 (km)
        Vector3 enuPositionKm;

        // 관측자 기준 ENU 방향 단위벡터
        Vector3 enuUnitDirection;

        // 관측자와 위성 사이의 거리 (km)
        double rangeKm{0.0};

        // ====================================
        // 2. 지평 좌표
        // ====================================

        HorizontalCoordinates horizontal;

        // ====================================
        // 3. 평균 적도 좌표
        // ====================================

        // 관측 시점 기준 근사 평균 적도 방향
        EquatorialCoordinates
            meanOfDateCoordinates;

        // 관측 시점 기준 근사 평균 적도
        // 방향 단위벡터
        //
        // FOVGeometry와 연동할 때 사용한다.
        Vector3 meanOfDateUnitDirection;

        // ====================================
        // 4. 항성시 및 모델 정보
        // ====================================

        SiderealTime sidereal;

        // 장동, 극운동 등의 보정이 생략된
        // 근사 좌표 변환 사용 여부
        bool usedApproximateFrameTransform{true};

        // ====================================
        // 5. 관측 상태
        // ====================================

        // 기하학적 지평선 위에 존재하는지 확인
        bool isAboveHorizon() const noexcept
        {
            return horizontal.altitudeDeg > 0.0;
        }
    };
}