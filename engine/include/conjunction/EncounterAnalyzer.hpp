#pragma once

#include <optional>

#include "satellite/SatelliteState.hpp"

#include "conjunction/ConjunctionCharacteristics.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"

namespace orbit
{
    class EncounterAnalyzer
    {
    private:
        double timeTolerance_;

        struct BoundaryResult
        {
            TimeUtils::TimePoint timestamp{};

            double intervalSeconds{0.0};
        };

        BoundaryResult refineBoundary(
            const RelativeMotion& inside,
            const RelativeMotion& outside,
            double threshold,
            const ClosestApproachRefiner::Evaluator&
                evaluator,
            std::size_t& evaluations
        ) const;

        EncounterInterval findInterval(
            const ConjunctionScanResult& scan,
            const RelativeMotion& closest,
            const ClosestApproachRefiner::Evaluator&
                evaluator
        ) const;

    public:
        explicit EncounterAnalyzer(
            double timeTolerance = 0.1
        );

        double getTimeTolerance() const;

        // 기준 위성의 RTN 좌표계 생성
        static RTNFrame createRTNFrame(
            const SatelliteState& primary
        );

        // TEME 벡터를 RTN 축에 투영
        static Vector3 projectToRTN(
            const Vector3& vector,
            const RTNFrame& frame
        );

        // 두 속도 벡터 사이의 각도
        static std::optional<double> calculateAngle(
            const Vector3& first,
            const Vector3& second
        );

        // 순간적인 상대 운동 특성 분석
        static EncounterGeometry calculateGeometry(
            const SatelliteState& primary,
            const SatelliteState& secondary
        );

        // 정밀 TCA 기반 전체 근접 접근 분석
        ConjunctionCharacteristics analyze(
            const ConjunctionScanResult& scan,
            const RefinementResult& refinement,
            const SatelliteState& primaryAtTCA,
            const SatelliteState& secondaryAtTCA,
            const ClosestApproachRefiner::Evaluator&
                evaluator
        ) const;
    };
}