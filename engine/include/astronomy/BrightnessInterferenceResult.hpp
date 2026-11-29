#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "astronomy/InterferenceInterval.hpp"
#include "astronomy/ExposureInterferenceResult.hpp"
#include "astronomy/BrightnessInterferenceConfig.hpp"

namespace orbit
{
    // 1. 개별 위성 통과 구간의 밝기 분석 결과
    struct BrightnessIntervalResult
    {
        // Step 35에서 계산한 원본 기하학적 중첩 구간
        InterferenceInterval sourceInterval;

        // 광학 특성 데이터 존재 여부
        bool hasPhotometricProperties{false};

        // 밝기 조건을 충족한 추정 시간 구간
        std::vector<InterferenceTimeSpan> brightIntervals;

        // 광학 특성 누락 등으로 확인되지 않은 구간
        std::vector<InterferenceTimeSpan> unknownIntervals;

        // 샘플링 통계
        std::size_t evaluations{0};
        std::size_t brightSamples{0};
        std::size_t illuminatedSamples{0};
        std::size_t umbraSamples{0};
        std::size_t faintSamples{0};

        double maximumSampleGapSeconds{0.0};

        // 샘플링 과정에서 검출된 가장 밝은 등급
        std::optional<double> brightestMagnitude;

        std::optional<TimeUtils::TimePoint> brightestTime;

        // 모델 품질 정보
        bool usedApproximateFrameTransform{false};
        bool usedLambertianApproximation{false};
        bool usedUnmeasuredProperties{false};

        int getNoradId() const noexcept
        {
            return sourceInterval.noradId;
        }

        double getGeometricDurationSeconds() const
        {
            return sourceInterval.getDurationSeconds();
        }

        double getBrightDurationSeconds() const
        {
            double total = 0.0;

            for (const auto& interval : brightIntervals)
            {
                total += interval.getDurationSeconds();
            }

            return total;
        }

        double getUnknownDurationSeconds() const
        {
            double total = 0.0;

            for (const auto& interval : unknownIntervals)
            {
                total += interval.getDurationSeconds();
            }

            return total;
        }

        double getBrightDurationRatio() const
        {
            return std::clamp(
                getBrightDurationSeconds() /
                    getGeometricDurationSeconds(),
                0.0,
                1.0
            );
        }

        bool hasBrightInterference() const noexcept
        {
            return !brightIntervals.empty();
        }

        bool hasUnknownIntervals() const noexcept
        {
            return !unknownIntervals.empty();
        }

        bool hasQualityWarnings() const noexcept
        {
            return
                !hasPhotometricProperties ||
                hasUnknownIntervals() ||
                sourceInterval.hasQualityWarnings() ||
                usedApproximateFrameTransform ||
                usedLambertianApproximation ||
                usedUnmeasuredProperties;
        }
    };

    // 2. 단일 노출의 밝기 기반 방해 분석 결과
    struct BrightnessInterferenceResult
    {
        // 원본 기하학적 노출 분석 결과
        ExposureInterferenceResult geometricResult;

        BrightnessInterferenceConfig config;

        // 개별 위성별 밝기 분석 결과
        std::vector<BrightnessIntervalResult> intervalResults;

        // 밝기 조건을 충족한 구간의 합집합
        std::vector<InterferenceTimeSpan> mergedBrightIntervals;

        // 밝기를 확인하지 못한 구간의 합집합
        //
        // 밝기 충족 구간과 중첩될 수 있다.
        std::vector<InterferenceTimeSpan> mergedUnknownIntervals;

        std::size_t totalEvaluations{0};

        double maximumSampleGapSeconds{0.0};

        double executionMilliseconds{0.0};

        explicit BrightnessInterferenceResult(
            const ExposureInterferenceResult& source
        )
            : geometricResult(source)
        {
        }

        const std::string& getExposureId() const noexcept
        {
            return geometricResult.getExposureId();
        }

        const std::string& getTargetId() const noexcept
        {
            return geometricResult.getTargetId();
        }

        double getExposureDurationSeconds() const noexcept
        {
            return geometricResult.getExposureDurationSeconds();
        }

        double getGeometricOverlapSeconds() const
        {
            return geometricResult.getMergedOverlapSeconds();
        }

        std::size_t getAnalyzedIntervalCount() const noexcept
        {
            return intervalResults.size();
        }

        // 개별 위성의 밝기 충족 시간 단순 합계
        double getRawBrightOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& result : intervalResults)
            {
                total += result.getBrightDurationSeconds();
            }

            return total;
        }

        // 중복 제거된 밝기 충족 시간
        double getBrightOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& span : mergedBrightIntervals)
            {
                total += span.getDurationSeconds();
            }

            return total;
        }

        double getUnknownOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& span : mergedUnknownIntervals)
            {
                total += span.getDurationSeconds();
            }

            return total;
        }

        double getDuplicateBrightOverlapSeconds() const
        {
            return std::max(
                0.0,
                getRawBrightOverlapSeconds() -
                    getBrightOverlapSeconds()
            );
        }

        // 전체 노출 시간 대비 밝기 충족 중첩 비율
        double getBrightInterferenceRatio() const
        {
            return std::clamp(
                getBrightOverlapSeconds() /
                    getExposureDurationSeconds(),
                0.0,
                1.0
            );
        }

        double getBrightInterferencePercentage() const
        {
            return getBrightInterferenceRatio() * 100.0;
        }

        // 기하학적 중첩 시간 대비 밝기 충족 비율
        double getBrightFractionOfGeometricOverlap() const
        {
            const double duration =
                getGeometricOverlapSeconds();

            if (duration <= 0.0)
            {
                return 0.0;
            }

            return std::clamp(
                getBrightOverlapSeconds() / duration,
                0.0,
                1.0
            );
        }

        bool hasBrightInterference() const noexcept
        {
            return !mergedBrightIntervals.empty();
        }

        bool hasUnknownIntervals() const noexcept
        {
            return !mergedUnknownIntervals.empty();
        }

        // 서로 다른 밝기 충족 위성 목록
        std::vector<int> getBrightSatelliteIds() const
        {
            std::vector<int> ids;

            for (const auto& result : intervalResults)
            {
                if (result.hasBrightInterference())
                {
                    ids.push_back(result.getNoradId());
                }
            }

            std::sort(ids.begin(), ids.end());

            ids.erase(
                std::unique(ids.begin(), ids.end()),
                ids.end()
            );

            return ids;
        }

        std::size_t getBrightSatelliteCount() const
        {
            return getBrightSatelliteIds().size();
        }

        // 전체 위성 샘플 중 가장 밝은 등급
        std::optional<double> getBrightestMagnitude() const
        {
            std::optional<double> brightest;

            for (const auto& result : intervalResults)
            {
                if (!result.brightestMagnitude.has_value())
                {
                    continue;
                }

                if (
                    !brightest.has_value() ||
                    result.brightestMagnitude.value() <
                        brightest.value()
                )
                {
                    brightest = result.brightestMagnitude;
                }
            }

            return brightest;
        }

        // 기하학적 분석 및 광학 특성 데이터 충족 여부
        //
        // 모든 연속 시각의 밝기를 확인했다는
        // 의미는 아니다.
        bool hasCompleteCoverage() const noexcept
        {
            if (!geometricResult.hasCompleteCoverage())
            {
                return false;
            }

            if (
                intervalResults.size() !=
                geometricResult.interferenceIntervals.size()
            )
            {
                return false;
            }

            for (const auto& result : intervalResults)
            {
                if (
                    !result.hasPhotometricProperties ||
                    result.hasUnknownIntervals() ||
                    result.evaluations == 0
                )
                {
                    return false;
                }
            }

            return !hasUnknownIntervals();
        }

        bool hasQualityWarnings() const noexcept
        {
            if (
                !hasCompleteCoverage() ||
                geometricResult.hasQualityWarnings()
            )
            {
                return true;
            }

            for (const auto& result : intervalResults)
            {
                if (result.hasQualityWarnings())
                {
                    return true;
                }
            }

            return false;
        }
    };

    // 3. 전체 관측 세션의 밝기 기반 분석 결과
    struct SessionBrightnessInterferenceResult
    {
        std::string sessionId;
        std::string sessionName;

        std::vector<BrightnessInterferenceResult> exposureResults;

        std::size_t totalEvaluations{0};

        double executionMilliseconds{0.0};

        std::size_t getExposureCount() const noexcept
        {
            return exposureResults.size();
        }

        std::size_t getBrightAffectedExposureCount()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& result : exposureResults)
            {
                if (result.hasBrightInterference())
                {
                    ++count;
                }
            }

            return count;
        }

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

        double getTotalExposureSeconds() const noexcept
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total += result.getExposureDurationSeconds();
            }

            return total;
        }

        double getTotalGeometricOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total += result.getGeometricOverlapSeconds();
            }

            return total;
        }

        double getTotalBrightOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total += result.getBrightOverlapSeconds();
            }

            return total;
        }

        double getTotalUnknownOverlapSeconds() const
        {
            double total = 0.0;

            for (const auto& result : exposureResults)
            {
                total += result.getUnknownOverlapSeconds();
            }

            return total;
        }

        double getBrightInterferenceRatio() const
        {
            const double totalExposure =
                getTotalExposureSeconds();

            if (totalExposure <= 0.0)
            {
                return 0.0;
            }

            return std::clamp(
                getTotalBrightOverlapSeconds() /
                    totalExposure,
                0.0,
                1.0
            );
        }

        double getBrightInterferencePercentage() const
        {
            return getBrightInterferenceRatio() * 100.0;
        }

        double getBrightAffectedExposureRatio()
            const noexcept
        {
            if (exposureResults.empty())
            {
                return 0.0;
            }

            return
                static_cast<double>(
                    getBrightAffectedExposureCount()
                ) /
                static_cast<double>(
                    getExposureCount()
                );
        }

        bool hasCompleteCoverage() const noexcept
        {
            return
                !exposureResults.empty() &&
                getIncompleteExposureCount() == 0;
        }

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