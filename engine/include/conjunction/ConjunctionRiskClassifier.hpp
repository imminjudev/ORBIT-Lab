#pragma once

#include <string>

#include "conjunction/ConjunctionRisk.hpp"
#include "conjunction/ConjunctionIntervalMerger.hpp"

namespace orbit
{
    class ConjunctionRiskClassifier
    {
    private:
        ConjunctionRiskConfig config_;

    public:
        explicit ConjunctionRiskClassifier(
            const ConjunctionRiskConfig& config = {}
        );

        const ConjunctionRiskConfig&
        getConfig() const;

        // 최근접 거리 기반 등급 분류
        DistanceBand classifyDistance(
            double distanceKm
        ) const;

        // 통합된 하나의 이벤트 분류
        ClassifiedConjunction classify(
            const MergedConjunction& conjunction
        ) const;

        // 전체 카탈로그 후처리
        ConjunctionRiskReport generate(
            const CatalogConjunctionResult& catalog
        ) const;

        // 거리 등급 및 최근접 거리 기준 정렬
        static void sortEntries(
            std::vector<ClassifiedConjunction>& entries
        );

        static std::string bandToString(
            DistanceBand band
        );
    };
}