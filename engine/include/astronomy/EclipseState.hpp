
#pragma once

#include "core/TimeUtils.hpp"

namespace orbit
{
    // 위성 조명 상태
    enum class EclipseType
    {
        Sunlit,
        Penumbra,
        Umbra,
        Antumbra
    };

    struct EclipseState
    {
        EclipseType type{
            EclipseType::Sunlit
        };

        // 조명 비율 (0.0 ~ 1.0)
        double illuminationFraction{1.0};

        // 지구 겉보기 각반경 (degrees)
        double earthAngularRadius{0.0};

        // 태양 겉보기 각반경 (degrees)
        double sunAngularRadius{0.0};

        // 천체 중심 사이의 각거리 (degrees)
        double angularSeparation{0.0};

        // 계산 기준 시각
        TimeUtils::TimePoint timestamp{};

        // 태양광을 완전히 받는 상태
        bool isFullySunlit() const
        {
            return type == EclipseType::Sunlit;
        }

        // 태양광을 일부라도 받는 상태
        bool isIlluminated() const
        {
            return illuminationFraction > 0.0;
        }

        // 지구 본그림자 내부
        bool isInUmbra() const
        {
            return type == EclipseType::Umbra;
        }
    };
}
