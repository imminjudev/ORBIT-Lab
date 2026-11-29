#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "astronomy/ExposureInterval.hpp"
#include "astronomy/InterferenceInterval.hpp"

namespace orbit
{
    // ====================================
    // 1. 위성별 분석 범위 정보
    // ====================================

    struct ExposureAnalysisCoverage
    {
        int noradId{0};

        std::string satelliteName;

        // 해당 위성의 원본 분석 인덱스
        //
        // 분석 데이터가 없다면 nullopt
        std::optional<std::size_t>
            sourceAnalysisIndex;

        // 노출 구간 중 위성 분석 범위에
        // 포함되는 시간 구간
        //
        // 분석 데이터가 없거나
        // 양의 시간 중첩이 없다면 nullopt
        std::optional<InterferenceTimeSpan>
            analyzedOverlap;

        // 원본 분석의 최대 샘플링 간격
        double maximumSampleGapSeconds{0.0};

        bool usedApproximateFrameTransform{false};

        bool sourceHasRefinementWarnings{false};

        bool hasAnalysis() const noexcept
        {
            return sourceAnalysisIndex.has_value();
        }

        double getCoveredDurationSeconds() const
        {
            if (!analyzedOverlap.has_value())
            {
                return 0.0;
            }

            return analyzedOverlap->getDurationSeconds();
        }

        // 분석 범위가 전체 노출을 포함하는가?
        bool coversEntireExposure(
            const ExposureInterval& exposure
        ) const noexcept
        {
            return
                hasAnalysis() &&
                analyzedOverlap.has_value() &&
                analyzedOverlap->isValid() &&

                analyzedOverlap->startTime <=
                    exposure.getStartTime() &&

                analyzedOverlap->endTime >=
                    exposure.getEndTime();
        }
    };

    // ====================================
    // 2. 단일 노출 방해 분석 결과
    // ====================================

    struct ExposureInterferenceResult
    {
        // 분석 대상 노출 정보
        ExposureInterval exposure;

        // 개별 위성별 중첩 구간
        //
        // 서로 다른 위성의 통과 시간이
        // 중복될 수 있다.
        std::vector<InterferenceInterval>
            interferenceIntervals;

        // 중복을 제거한 시간 구간
        //
        // Analyzer에서 정렬 및 병합한 결과를
        // 저장하며 서로 중첩되지 않아야 한다.
        std::vector<InterferenceTimeSpan>
            mergedIntervals;

        // 분석 대상 위성별 범위 충족 여부
        std::vector<ExposureAnalysisCoverage>
            coverage;

        // 노출 구간 내에서 발견된
        // 지속 시간 0초의 통과 이벤트 수
        //
        // 중첩 시간 계산에는 포함하지 않는다.
        std::size_t instantaneousContactCount{0};

        explicit ExposureInterferenceResult(
            const ExposureInterval& exposureInterval
        )
            : exposure(exposureInterval)
        {
        }

        // ====================================
        // 3. 기본 노출 정보
        // ====================================

        const std::string&
        getExposureId() const noexcept
        {
            return exposure.getId();
        }

        const std::string&
        getTargetId() const noexcept
        {
            return exposure.getTargetId();
        }

        double getExposureDurationSeconds()
            const noexcept
        {
            return exposure.getDurationSeconds();
        }

        // ====================================
        // 4. 방해 후보 통계
        // ====================================

        std::size_t getInterferenceCount()
            const noexcept
        {
            return interferenceIntervals.size();
        }

        std::size_t getMergedIntervalCount()
            const noexcept
        {
            return mergedIntervals.size();
        }

        // 양의 지속 시간을 가진 방해 후보
        bool hasDetectedInterference()
            const noexcept
        {
            return !interferenceIntervals.empty();
        }

        // 지속 시간이 0초인 접촉도 포함
        bool hasDetectedContact()
            const noexcept
        {
            return
                hasDetectedInterference() ||
                instantaneousContactCount > 0;
        }

        // 서로 다른 방해 위성의 NORAD ID 목록
        std::vector<int>
        getInterferingSatelliteIds() const
        {
            std::vector<int> ids;

            ids.reserve(interferenceIntervals.size());

            for (const auto& interval :
                 interferenceIntervals)
            {
                ids.push_back(interval.noradId);
            }

            std::sort(ids.begin(), ids.end());

            ids.erase(
                std::unique(ids.begin(), ids.end()),
                ids.end()
            );

            return ids;
        }

        std::size_t
        getInterferingSatelliteCount() const
        {
            return getInterferingSatelliteIds().size();
        }

        // ====================================
        // 5. 중첩 시간 계산
        // ====================================

        // 개별 위성 중첩 시간의 단순 합계
        //
        // 중복 시간을 포함하므로 전체 노출
        // 시간보다 클 수 있다.
        double getRawOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& interval :
                 interferenceIntervals)
            {
                total += interval.getDurationSeconds();
            }

            return total;
        }

        // 중복 구간을 제거한 전체 중첩 시간
        double getMergedOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& interval : mergedIntervals)
            {
                total += interval.getDurationSeconds();
            }

            return total;
        }

        // 중복 합산으로 인해 추가 계산된 시간
        double getDuplicateOverlapSeconds() const
        {
            return std::max(
                0.0,
                getRawOverlapSeconds() -
                    getMergedOverlapSeconds()
            );
        }

        // 검출된 방해 후보가 없는 노출 시간
        //
        // 실제로 안전한 관측 시간임을
        // 보장하지 않는다.
        double getNoDetectedInterferenceSeconds()
            const
        {
            return std::max(
                0.0,
                getExposureDurationSeconds() -
                    getMergedOverlapSeconds()
            );
        }

        // ====================================
        // 6. 중첩 비율
        // ====================================

        // 반환 범위: 0.0 ~ 1.0
        //
        // 실제 이미지 손상률이 아니라
        // 기하학적 시간 중첩 비율이다.
        double getInterferenceRatio() const
        {
            return std::clamp(
                getMergedOverlapSeconds() /
                    getExposureDurationSeconds(),
                0.0,
                1.0
            );
        }

        double getInterferencePercentage() const
        {
            return getInterferenceRatio() * 100.0;
        }

        // ====================================
        // 7. 분석 범위 충족 여부
        // ====================================

        std::size_t getExpectedSatelliteCount()
            const noexcept
        {
            return coverage.size();
        }

        std::size_t getFullyCoveredSatelliteCount()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& item : coverage)
            {
                if (item.coversEntireExposure(exposure))
                {
                    ++count;
                }
            }

            return count;
        }

        std::size_t getIncompleteSatelliteCount()
            const noexcept
        {
            return
                getExpectedSatelliteCount() -
                getFullyCoveredSatelliteCount();
        }

        bool hasCompleteCoverage() const noexcept
        {
            // 분석 대상 위성이 지정되지 않은
            // 빈 목록은 검증 완료로 취급하지 않는다.
            return
                !coverage.empty() &&
                getIncompleteSatelliteCount() == 0;
        }

        // ====================================
        // 8. 분석 품질 및 경고
        // ====================================

        bool usesApproximateFrameTransform()
            const noexcept
        {
            for (const auto& item : coverage)
            {
                if (
                    item.analyzedOverlap.has_value() &&
                    item.usedApproximateFrameTransform
                )
                {
                    return true;
                }
            }

            for (const auto& interval :
                 interferenceIntervals)
            {
                if (interval.usedApproximateFrameTransform)
                {
                    return true;
                }
            }

            return false;
        }

        bool hasSuspectedDiscontinuity()
            const noexcept
        {
            for (const auto& interval :
                 interferenceIntervals)
            {
                if (interval.suspectedDiscontinuity)
                {
                    return true;
                }
            }

            return false;
        }

        bool hasRefinementWarnings() const noexcept
        {
            for (const auto& item : coverage)
            {
                if (
                    item.analyzedOverlap.has_value() &&
                    item.sourceHasRefinementWarnings
                )
                {
                    return true;
                }
            }

            for (const auto& interval :
                 interferenceIntervals)
            {
                if (
                    interval.hasUnconvergedBoundary() ||
                    interval.suspectedDiscontinuity
                )
                {
                    return true;
                }
            }

            return false;
        }

        bool hasQualityWarnings() const noexcept
        {
            return
                !hasCompleteCoverage() ||
                usesApproximateFrameTransform() ||
                hasRefinementWarnings();
        }
    };

    // ====================================
    // 9. 전체 관측 세션 분석 결과
    // ====================================

    struct SessionInterferenceResult
    {
        std::string sessionId;
        std::string sessionName;

        // 개별 노출 분석 결과
        std::vector<ExposureInterferenceResult>
            exposureResults;

        std::size_t getExposureCount()
            const noexcept
        {
            return exposureResults.size();
        }

        // 양의 시간 중첩이 검출된 노출 수
        std::size_t getAffectedExposureCount()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& result : exposureResults)
            {
                if (result.hasDetectedInterference())
                {
                    ++count;
                }
            }

            return count;
        }

        // 전체 노출 구간에 대한 위성 분석
        // 데이터가 부족한 노출 수
        std::size_t getIncompleteExposureCount()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& result : exposureResults)
            {
                if (!result.hasCompleteCoverage())
                {
                    ++count;
                }
            }

            return count;
        }

        bool hasCompleteCoverage() const noexcept
        {
            return
                !exposureResults.empty() &&
                getIncompleteExposureCount() == 0;
        }

        // ====================================
        // 10. 세션 전체 시간 통계
        // ====================================

        double getTotalExposureSeconds()
            const noexcept
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total +=
                    result.getExposureDurationSeconds();
            }

            return total;
        }

        double getTotalRawOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total += result.getRawOverlapSeconds();
            }

            return total;
        }

        double getTotalInterferenceSeconds() const
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total += result.getMergedOverlapSeconds();
            }

            return total;
        }

        double getTotalNoDetectedInterferenceSeconds()
            const
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total +=
                    result.getNoDetectedInterferenceSeconds();
            }

            return total;
        }

        // ====================================
        // 11. 세션 전체 중첩 비율
        // ====================================

        // 전체 노출 시간에 대한 중첩 비율
        double getInterferenceRatio() const
        {
            const double totalExposure =
                getTotalExposureSeconds();

            if (totalExposure <= 0.0)
            {
                return 0.0;
            }

            return std::clamp(
                getTotalInterferenceSeconds() /
                    totalExposure,
                0.0,
                1.0
            );
        }

        double getInterferencePercentage() const
        {
            return getInterferenceRatio() * 100.0;
        }

        // 중첩이 검출된 노출 개수의 비율
        //
        // 시간 기반 중첩 비율과는 다르다.
        double getAffectedExposureRatio()
            const noexcept
        {
            if (exposureResults.empty())
            {
                return 0.0;
            }

            return
                static_cast<double>(
                    getAffectedExposureCount()
                ) /
                static_cast<double>(
                    getExposureCount()
                );
        }

        // ====================================
        // 12. 세션 전체 품질 경고
        // ====================================

        bool hasQualityWarnings() const noexcept
        {
            if (!hasCompleteCoverage())
            {
                return true;
            }

            for (const auto& result : exposureResults)
            {
                if (result.hasQualityWarnings())
                {
                    return true;
                }
            }

            return false;
        }
    };
}