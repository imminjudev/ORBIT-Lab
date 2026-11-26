
#pragma once

#include "SGP4.h"

#include "core/TimeUtils.hpp"
#include "satellite/TLE.hpp"
#include "satellite/OMM.hpp"
#include "satellite/SatelliteState.hpp"

namespace orbit
{
    class SGP4Propagator
    {
    private:
        elsetrec record_{};

        TimeUtils::TimePoint epoch_{};

        int noradId_{0};
        bool initialized_{false};

    public:
        SGP4Propagator() = default;

        // OMM 기반 초기화
        void initialize(const OMM& omm);

        // TLE 기반 초기화
        void initialize(const TLE& tle);

        // 특정 UTC 시각의 궤도 계산
        SatelliteState propagate(
            const TimeUtils::TimePoint& time
        ) const;

        // Epoch 기준 경과 시간으로 궤도 계산
        SatelliteState propagateMinutes(
            double minutes
        ) const;

        // Getter
        TimeUtils::TimePoint getEpoch() const;
        bool isInitialized() const;
    };
}
