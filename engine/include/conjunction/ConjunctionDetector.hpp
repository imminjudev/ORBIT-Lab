
#pragma once

#include <vector>
#include <ostream>

#include "propagation/SGP4Propagator.hpp"

#include "conjunction/ConjunctionScan.hpp"

namespace orbit
{
    class ConjunctionDetector
    {
    private:
        ConjunctionSearchConfig config_;

        // 지역 최솟값 후보 탐색
        void detectLocalMinima(
            ConjunctionScanResult& result
        ) const;

        // 기준 거리 이하의 샘플 구간 탐색
        void detectScreeningWindows(
            ConjunctionScanResult& result
        ) const;

    public:
        explicit ConjunctionDetector(
            const ConjunctionSearchConfig&
                config = {}
        );

        const ConjunctionSearchConfig&
        getConfig() const;

        // 두 위성의 일정 기간 상대 운동 탐색
        ConjunctionScanResult scan(
            const SGP4Propagator& primary,
            const SGP4Propagator& secondary,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        ) const;

        // 이미 계산된 샘플을 분석
        ConjunctionScanResult analyzeSamples(
            std::vector<RelativeMotion> samples
        ) const;

        // 전체 거리 변화 CSV 출력
        static void writeCSV(
            const ConjunctionScanResult& result,
            std::ostream& output
        );
    };
}
