
#pragma once

#include <string>

namespace orbit
{
    struct OMM
    {
        // 위성 식별 정보
        std::string name;
        std::string objectId;
        int noradId{0};

        // 기준 시각 (UTC)
        std::string epoch;

        // 궤도 요소
        double inclination{0.0};
        double raan{0.0};
        double eccentricity{0.0};
        double argumentOfPerigee{0.0};
        double meanAnomaly{0.0};
        double meanMotion{0.0};

        // SGP4 관련 계수
        double bstar{0.0};
        double meanMotionDot{0.0};
        double meanMotionDDot{0.0};

        // 추가 정보
        int revolutionNumber{0};
        int ephemerisType{0};
    };
}
