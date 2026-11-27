#pragma once

#include <optional>
#include <cstddef>

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"
#include "conjunction/ConjunctionEvent.hpp"

namespace orbit
{
    // RTN 좌표계의 세 단위 벡터
    struct RTNFrame
    {
        Vector3 radial;
        Vector3 transverse;
        Vector3 normal;
    };

    // 최근접 시점의 상대 운동 특성
    struct EncounterGeometry
    {
        RTNFrame frame;

        RelativeMotion motion;

        // RTN 기준 상대 위치 (km)
        Vector3 relativePositionRTN;

        // TEME 상대 속도의 RTN 축 투영 (km/s)
        Vector3 relativeVelocityRTN;

        // 두 위성 속도 벡터 사이의 각도 (deg)
        std::optional<double> encounterAngleDeg;

        double primarySpeed{0.0};
        double secondarySpeed{0.0};
    };

    // 기준 거리 이내의 후보 구간
    struct EncounterInterval
    {
        TimeUtils::TimePoint entryTime{};
        TimeUtils::TimePoint exitTime{};

        // 탐색 시작 또는 종료 시각에 도달했는지
        bool clippedAtStart{false};
        bool clippedAtEnd{false};

        // 경계 탐색의 최종 구간 폭
        double entryUncertaintySeconds{0.0};
        double exitUncertaintySeconds{0.0};

        // 경계 정밀화를 위해 추가 계산한 횟수
        std::size_t evaluations{0};

        double getDurationSeconds() const
        {
            return TimeUtils::minutesBetween(
                entryTime,
                exitTime
            ) * 60.0;
        }
    };

    // 최종 근접 접근 특성 분석 결과
    struct ConjunctionCharacteristics
    {
        ConjunctionEvent event;

        EncounterGeometry geometry;

        // 기준 거리 이내인 경우에만 존재
        std::optional<EncounterInterval> interval;

        bool hasEncounterInterval() const
        {
            return interval.has_value();
        }
    };
}