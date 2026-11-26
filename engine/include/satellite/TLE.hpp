
#pragma once

#include <string>

namespace orbit
{
    struct TLE
    {
        // 위성 식별 정보
        std::string name;
        int noradId{0};

        // 원본 TLE 문자열
        std::string line1;
        std::string line2;

        // 기준 시각
        int epochYear{0};
        double epochDay{0.0};

        // 궤도 요소
        double inclination{0.0};
        double raan{0.0};
        double eccentricity{0.0};
        double argumentOfPerigee{0.0};
        double meanAnomaly{0.0};
        double meanMotion{0.0};

        // 기준 시각에서의 공전 번호
        int revolutionNumber{0};
    };
}
