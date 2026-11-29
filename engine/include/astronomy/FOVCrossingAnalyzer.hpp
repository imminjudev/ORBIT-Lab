#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/TimeUtils.hpp"

#include "astronomy/FieldOfView.hpp"
#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/SatelliteDirectionCalculator.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"
#include "astronomy/FOVCrossingConfig.hpp"
#include "astronomy/FOVCrossingSample.hpp"
#include "astronomy/FOVCrossingEvent.hpp"
#include "astronomy/FOVCrossingRefiner.hpp"

#include "observation/Observer.hpp"
#include "propagation/SGP4Propagator.hpp"

namespace orbit
{
    // ====================================
    // 1. 전체 시야 통과 분석 결과
    // ====================================

    struct FOVCrossingAnalysisResult
    {
        int noradId{0};

        std::string satelliteName;

        std::string targetId;
        std::string targetName;

        TimeUtils::TimePoint startTime{};
        TimeUtils::TimePoint endTime{};

        FOVCrossingConfig config;

        // 전체 시야 통과 이벤트
        std::vector<FOVCrossingEvent> events;

        // ====================================
        // 탐색 통계
        // ====================================

        // 기본 및 세부 시간 샘플 평가 횟수
        std::size_t samplingEvaluations{0};

        // 시야 통과 조건을 충족한 시간 샘플 수
        std::size_t candidateSamples{0};

        // 경계 및 최근접 방향 추가 평가 횟수
        std::size_t refinementEvaluations{0};

        // 실제 샘플링 최대 시간 간격
        double maximumSampleGapSeconds{0.0};

        // 수렴하지 않은 경계 탐색 횟수
        std::size_t unconvergedBoundaries{0};

        // 수렴하지 않은 최근접 방향 탐색 횟수
        std::size_t unconvergedClosestApproaches{0};

        // 최근접 방향 정밀화 과정에서
        // 내부 연속성에 문제가 발견된 이벤트 인덱스
        //
        // 인덱스는 events 벡터의 0-based index다.
        std::vector<std::size_t>
            suspectedDiscontinuousEvents;

        bool usedApproximateFrameTransform{false};

        // ====================================
        // 결과 Getter
        // ====================================

        std::size_t getEventCount() const noexcept
        {
            return events.size();
        }

        std::size_t getTotalEvaluations()
            const noexcept
        {
            return samplingEvaluations +
                   refinementEvaluations;
        }

        bool hasEvents() const noexcept
        {
            return !events.empty();
        }

        std::size_t getCompleteEventCount()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& event : events)
            {
                if (event.isComplete())
                {
                    ++count;
                }
            }

            return count;
        }

        std::size_t getClippedEventCount()
            const noexcept
        {
            return events.size() -
                   getCompleteEventCount();
        }

        // 검출된 각 이벤트의 지속 시간 합계
        double getTotalDurationSeconds()
            const noexcept
        {
            double total = 0.0;

            for (const auto& event : events)
            {
                total += event.getDurationSeconds();
            }

            return total;
        }

        bool hasDetectedDiscontinuity()
            const noexcept
        {
            return
                !suspectedDiscontinuousEvents.empty();
        }

        bool hasRefinementWarnings()
            const noexcept
        {
            return
                unconvergedBoundaries > 0 ||
                unconvergedClosestApproaches > 0 ||
                hasDetectedDiscontinuity();
        }
    };

    // ====================================
    // 2. FOV Crossing Analyzer
    // ====================================

    class FOVCrossingAnalyzer
    {
    public:
        using Evaluator =
            FOVCrossingRefiner::Evaluator;

    private:
        FOVCrossingConfig config_;

        TargetVisibilityAnalyzer
            targetAnalyzer_;

        FOVCrossingRefiner refiner_;

        // 분석 범위 검사
        static void validateSearchInterval(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end
        );

        // 개별 평가 결과 검증
        void validateSample(
            const FOVCrossingSample& sample,
            const TimeUtils::TimePoint& expectedTime
        ) const;

    public:
        explicit FOVCrossingAnalyzer(
            const FOVCrossingConfig& config = {}
        );

        const FOVCrossingConfig&
        getConfig() const noexcept;

        // ====================================
        // 3. 특정 시각의 시야 분석
        // ====================================

        FOVCrossingSample evaluate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const AstronomicalTarget& target,
            const FieldOfView& fieldOfView,
            const TimeUtils::TimePoint& time,
            double positionAngleDeg = 0.0
        ) const;

        // ====================================
        // 4. 실제 위성 기반 분석
        // ====================================

        FOVCrossingAnalysisResult analyze(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const AstronomicalTarget& target,
            const FieldOfView& fieldOfView,
            const std::string& satelliteName,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end,
            double positionAngleDeg = 0.0
        ) const;

        // ====================================
        // 5. 사용자 정의 평가 함수 기반 분석
        // ====================================

        // 합성 데이터 테스트 또는 외부 계산 결과
        // 연동에 사용할 수 있다.
        //
        // 모든 샘플은 동일 위성 및 천체를 참조하고,
        // 요청된 시각과 관측 설정이 일치해야 한다.
        FOVCrossingAnalysisResult analyze(
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end,
            const std::string& satelliteName,
            const Evaluator& evaluator
        ) const;
    };
}