
#pragma once

#include <string>

#include "core/TimeUtils.hpp"

#include "coordinates/TopocentricCoordinate.hpp"

#include "astronomy/SolarPosition.hpp"
#include "astronomy/EclipseState.hpp"

namespace orbit
{
    // 광학 관측 분석 설정
    struct OpticalVisibilityConfig
    {
        // 최소 위성 고도각 (degrees)
        double minElevation{10.0};

        // 최대 태양 고도각 (degrees)
        double maxSolarElevation{-6.0};

        // 최소 위성 조명 비율 (0 ~ 1)
        double minIllumination{0.1};

        // 기본 탐색 간격 (seconds)
        double stepSeconds{5.0};

        // 경계 탐색 정밀도 (seconds)
        double timeTolerance{0.1};
    };

    // 특정 시점의 광학 관측 상태
    struct OpticalVisibilityState
    {
        TimeUtils::TimePoint timestamp{};

        // 위성의 관측 방향
        TopocentricCoordinate satelliteObservation;

        // 관측자 기준 태양 위치
        SolarObservation solarObservation;

        // 위성 조명 상태
        EclipseState eclipseState;

        // 각 조건의 충족 여부
        bool elevationSatisfied{false};

        bool darknessSatisfied{false};

        bool illuminationSatisfied{false};

        // 최종 광학 관측 후보 판정
        bool isVisible() const
        {
            return elevationSatisfied &&
                   darknessSatisfied &&
                   illuminationSatisfied;
        }
    };

    // 하나의 광학 관측 후보 구간
    struct OpticalObservationWindow
    {
        int noradId{0};

        std::string satelliteName;
        std::string observerName;

        // 관측 후보 시작
        OpticalVisibilityState start;

        // 관측 후보 종료
        OpticalVisibilityState end;

        // 관측 구간 중 가장 높은 고도각 샘플
        OpticalVisibilityState bestObservation;

        // 통과 구간 경계에 의해 잘렸는지 여부
        bool clippedAtStart{false};
        bool clippedAtEnd{false};

        // 관측 지속 시간 (seconds)
        double getDurationSeconds() const
        {
            return TimeUtils::minutesBetween(
                start.timestamp,
                end.timestamp
            ) * 60.0;
        }

        // 관측 지속 시간 (minutes)
        double getDurationMinutes() const
        {
            return TimeUtils::minutesBetween(
                start.timestamp,
                end.timestamp
            );
        }
    };
}
