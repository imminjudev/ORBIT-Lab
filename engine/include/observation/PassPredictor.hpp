
#pragma once

#include <vector>
#include <string>

#include "core/TimeUtils.hpp"
#include "observation/Observer.hpp"
#include "observation/PassPrediction.hpp"
#include "propagation/SGP4Propagator.hpp"

namespace orbit
{
    // 위성 통과 탐색 설정
    struct PassSearchConfig
    {
        // 최소 관측 고도각 (degrees)
        double minElevation{10.0};

        // 기본 탐색 간격 (seconds)
        double stepSeconds{30.0};

        // 경계 탐색 시간 정밀도 (seconds)
        double timeTolerance{0.1};
    };

    class PassPredictor
    {
    private:
        PassSearchConfig config_;

        // 이분법 기반 경계 시각 정밀 탐색
        PassEvent refineBoundary(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const PassEvent& left,
            const PassEvent& right
        ) const;

    public:
        // 생성자
        explicit PassPredictor(
            const PassSearchConfig& config = {}
        );

        // 탐색 설정 반환
        const PassSearchConfig&
        getConfig() const;

        // 특정 시점의 관측 정보 계산
        PassEvent evaluate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& time
        ) const;

        // 최소 고도각 충족 여부
        bool isVisible(
            const PassEvent& event
        ) const;

        // 일정 기간 동안 위성 통과 탐색
        std::vector<PassPrediction> predictPasses(
            const SGP4Propagator& propagator,
            const Observer& observer,
            int noradId,
            const std::string& satelliteName,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;
    };
}
