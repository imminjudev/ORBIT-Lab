#pragma once

#include <vector>

#include "conjunction/ConjunctionRisk.hpp"

namespace orbit
{
    class ConjunctionIntervalMerger
    {
    public:
        ConjunctionIntervalMerger() = delete;

        // 같은 위성 쌍의 겹치는 구간 통합
        static std::vector<MergedConjunction> merge(
            const std::vector<ConjunctionCharacteristics>&
                encounters
        );
    };
}