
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
        double minElevation{10.0};
        double stepSeconds{30.0};
        double timeTolerance{0.1};
    };

    class PassPredictor
    {
    private:
        PassSearchConfig config_;

        // 극값 탐색 유형
        enum class ExtremumType
        {
            MaximumElevation,
            MinimumRange
        };

        // 이분법 기반 경계 탐색
        PassEvent refineBoundary(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const PassEvent& left,
            const PassEvent& right
        ) const;

        // 삼분 탐색 기반 극값 계산
        PassEvent refineExtremum(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end,
            const PassEvent& initialBest,
            ExtremumType type
        ) const;

        // 위성 통과 결과 정밀화
        void finalizePass(
            const SGP4Propagator& propagator,
            const Observer& observer,
            PassPrediction& pass
        ) const;

    public:
        explicit PassPredictor(
            const PassSearchConfig& config = {}
        );

        const PassSearchConfig&
        getConfig() const;

        // 특정 시점의 관측 정보
        PassEvent evaluate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const TimeUtils::TimePoint& time
        ) const;

        // 최소 고도각 충족 여부
        bool isVisible(
            const PassEvent& event
        ) const;

        // 위성 통과 탐색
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
