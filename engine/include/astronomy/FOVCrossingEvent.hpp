#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>

#include "core/TimeUtils.hpp"

#include "astronomy/FOVCrossingSample.hpp"

namespace orbit
{
    // 하나의 연속적인 위성 시야 통과 구간
    struct FOVCrossingEvent
    {
        // ====================================
        // 1. 위성 및 천체 식별 정보
        // ====================================

        int noradId{0};

        std::string satelliteName;

        std::string targetId;

        std::string targetName;

        // ====================================
        // 2. 진입 및 이탈 시점
        // ====================================

        // 진입 경계의 포함 측 샘플
        FOVCrossingSample entry;

        // 이탈 경계의 포함 측 샘플
        FOVCrossingSample exit;

        // ====================================
        // 3. 최근접 방향 정보
        // ====================================

        // 검출된 통과 구간에서 찾은
        // 최소 각거리 샘플
        //
        // 연속 시간상의 전역 최솟값임을
        // 보장하는 것은 아니다.
        FOVCrossingSample closestApproach;

        // ====================================
        // 4. 분석 구간 경계 상태
        // ====================================

        // 분석 시작 시점에 이미 시야 내부라면
        // 실제 진입 시각은 알 수 없다.
        bool entryClipped{false};

        // 분석 종료 시점에도 시야 내부라면
        // 실제 이탈 시각은 알 수 없다.
        bool exitClipped{false};

        // ====================================
        // 5. 정밀 탐색 상태
        // ====================================

        bool entryRefined{false};

        bool exitRefined{false};

        bool closestApproachRefined{false};

        // 진입 경계의 최종 시간 구간 폭
        //
        // 정밀 탐색을 수행하지 않았거나
        // 분석 범위에 의해 잘렸다면 nullopt
        std::optional<double>
            entryBoundaryWidthSeconds;

        // 이탈 경계의 최종 시간 구간 폭
        std::optional<double>
            exitBoundaryWidthSeconds;

        // ====================================
        // 6. 탐색 통계
        // ====================================

        // 통과 구간에 속한 기본 및 세부 샘플 수
        std::size_t sampleCount{0};

        // 해당 이벤트의 경계 및 최소 각거리
        // 정밀 탐색에서 사용한 추가 평가 횟수
        std::size_t refinementEvaluations{0};

        // ====================================
        // 7. 모델 정보
        // ====================================

        bool usedApproximateFrameTransform{true};

        // ====================================
        // 8. 시간 Getter
        // ====================================

        const TimeUtils::TimePoint&
        getEntryTime() const noexcept
        {
            return entry.getTimestamp();
        }

        const TimeUtils::TimePoint&
        getExitTime() const noexcept
        {
            return exit.getTimestamp();
        }

        const TimeUtils::TimePoint&
        getClosestApproachTime() const noexcept
        {
            return closestApproach.getTimestamp();
        }

        // 검출된 구간의 지속 시간 (seconds)
        //
        // 실제 경계가 분석 범위 바깥에 있으면
        // 관측된 부분 구간의 지속 시간을 반환한다.
        double getDurationSeconds() const noexcept
        {
            return std::chrono::duration<double>(
                getExitTime() - getEntryTime()
            ).count();
        }

        // 지속 시간 (minutes)
        double getDurationMinutes() const noexcept
        {
            return getDurationSeconds() / 60.0;
        }

        // ====================================
        // 9. 최근접 관측 정보
        // ====================================

        double getMinimumAngularSeparationDeg()
            const noexcept
        {
            return
                closestApproach
                    .getAngularSeparationDeg();
        }

        // 최소 각거리 시점에서의 위성 거리 (km)
        //
        // 통과 구간 전체의 최소 거리와는
        // 다른 값이다.
        double getClosestApproachRangeKm()
            const noexcept
        {
            return closestApproach.getRangeKm();
        }

        // 최소 각거리 시점의 위성 고도
        double getClosestApproachAltitudeDeg()
            const noexcept
        {
            return
                closestApproach
                    .satelliteDirection
                    .horizontal
                    .altitudeDeg;
        }

        // 최소 각거리 시점의 위성 방위각
        double getClosestApproachAzimuthDeg()
            const noexcept
        {
            return
                closestApproach
                    .satelliteDirection
                    .horizontal
                    .azimuthDeg;
        }

        // 최근접 시점에서 방위각이 정의되는지 확인
        bool isClosestApproachAzimuthDefined()
            const noexcept
        {
            return
                closestApproach
                    .satelliteDirection
                    .horizontal
                    .azimuthDefined;
        }

        // ====================================
        // 10. 통과 구간 상태
        // ====================================

        // 분석 범위에 의해 잘린 통과인가?
        bool isClipped() const noexcept
        {
            return entryClipped || exitClipped;
        }

        // 진입 및 이탈 경계가 모두
        // 분석 범위 안에서 검출되었는가?
        bool isComplete() const noexcept
        {
            return !entryClipped && !exitClipped;
        }

        // 양쪽 경계의 정밀 탐색이
        // 모두 허용 오차를 충족했는가?
        bool isFullyRefined() const noexcept
        {
            return
                isComplete() &&
                entryRefined &&
                exitRefined;
        }

        // ====================================
        // 11. 결과 유효성 검사
        // ====================================

        // 진입 <= 최근접 <= 이탈
        bool hasValidTimeOrder() const noexcept
        {
            return
                getEntryTime() <=
                    getClosestApproachTime() &&

                getClosestApproachTime() <=
                    getExitTime();
        }

        // 세 대표 샘플이 모두 통과 조건을
        // 충족하는지 검사한다.
        bool hasValidSamples() const
        {
            return
                entry.isCrossingCandidate() &&
                exit.isCrossingCandidate() &&
                closestApproach.isCrossingCandidate();
        }

        // 위성 및 천체 식별 정보가
        // 모든 대표 샘플에서 일치하는지 확인
        bool hasConsistentIdentity() const
        {
            return
                noradId > 0 &&

                !targetId.empty() &&

                entry.getNoradId() == noradId &&

                exit.getNoradId() == noradId &&

                closestApproach.getNoradId() ==
                    noradId &&

                entry.targetVisibility.targetId ==
                    targetId &&

                exit.targetVisibility.targetId ==
                    targetId &&

                closestApproach
                    .targetVisibility.targetId ==
                    targetId;
        }

        // 검출된 이벤트의 기본 유효성 검사
        //
        // 연속 시간상의 모든 샘플이
        // 통과 조건을 만족함을 증명하지는 않는다.
        bool isValid() const
        {
            return
                sampleCount > 0 &&
                hasValidTimeOrder() &&
                hasValidSamples() &&
                hasConsistentIdentity();
        }
    };
}