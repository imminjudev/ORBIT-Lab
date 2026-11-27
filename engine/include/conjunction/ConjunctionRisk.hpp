#pragma once

#include <array>
#include <vector>
#include <cstddef>

#include "conjunction/CatalogConjunctionResult.hpp"

namespace orbit
{
    // 거리 기반 분류이며 충돌 확률이 아님
    enum class DistanceBand
    {
        CriticalDistance = 0,
        HighProximity,
        MediumProximity,
        LowProximity,
        Watch,
        Outside
    };

    // 사용자 지정 분류 설정
    struct ConjunctionRiskConfig
    {
        double criticalKm{1.0};
        double highKm{5.0};
        double mediumKm{10.0};
        double lowKm{50.0};
        double watchKm{100.0};

        // 작은 거리와 상대 속도를 가진 객체의
        // 추가 검토를 위한 초기 기준
        double associationDistanceKm{1.0};
        double associationSpeedKmS{0.01};
    };

    // 중복 구간 통합 결과
    struct MergedConjunction
    {
        // 가장 작은 최근접 거리의 원본 이벤트
        ConjunctionCharacteristics representative;

        // 통합된 근접 접근 구간
        EncounterInterval interval;

        // 통합에 포함된 원본 후보 개수
        std::size_t sourceCount{0};
    };

    // 최종 분류 결과
    struct ClassifiedConjunction
    {
        MergedConjunction conjunction;

        DistanceBand band{DistanceBand::Outside};

        // 탐색 기간 전체에 걸친 근접 상태
        bool persistentProximity{false};

        // 대표 TCA에서 거리와 상대 속도가 모두 작음
        bool lowRelativeMotion{false};

        // 객체 연관성 및 데이터 검토 필요
        bool requiresAssociationReview{false};
    };

    // 최종 분류 통계
    struct ConjunctionRiskStatistics
    {
        std::size_t rawEncounters{0};
        std::size_t mergedEncounters{0};
        std::size_t mergedDuplicates{0};

        std::size_t unresolvedCandidates{0};

        std::size_t persistentProximityCount{0};
        std::size_t lowRelativeMotionCount{0};
        std::size_t associationReviewCount{0};

        // DistanceBand 순서와 동일
        std::array<std::size_t, 6> bandCounts{};

        double mergingTimeMs{0.0};
        double classificationTimeMs{0.0};
        double totalTimeMs{0.0};
    };

    // 최종 카탈로그 후처리 결과
    struct ConjunctionRiskReport
    {
        TimeUtils::TimePoint searchStart{};
        TimeUtils::TimePoint searchEnd{};

        double screeningThresholdKm{0.0};

        ConjunctionRiskConfig config;

        std::vector<ClassifiedConjunction> entries;

        // 평탄 구간 및 미수렴 후보 보존
        std::vector<RefinementResult> unresolved;

        ConjunctionRiskStatistics statistics;
    };
}