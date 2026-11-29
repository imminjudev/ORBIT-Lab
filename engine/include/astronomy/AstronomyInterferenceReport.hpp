#pragma once

#include <string>
#include <vector>
#include <optional>
#include <cstddef>

#include "astronomy/AstronomyReportConfig.hpp"
#include "astronomy/ObservationOptimizationResult.hpp"
#include "astronomy/ObservationVisibilityResult.hpp"
#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/BrightnessInterferenceResult.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/FieldOfView.hpp"
#include "observation/Observer.hpp"

namespace orbit
{
    // 1. 데이터 출처 정보
    struct AstronomyReportSource
    {
        std::string orbitFormat;

        std::string orbitFile;

        std::string targetCatalogFile;

        std::string description;
    };

    // 2. 단일 관측 세션 통합 분석 결과
    struct AstronomyReportSession
    {
        ObservationSession session;

        SessionVisibilityResult visibility;

        std::optional<SessionInterferenceResult> geometric;

        std::optional<SessionBrightnessInterferenceResult>
            brightness;

        std::optional<std::size_t> candidateIndex;

        explicit AstronomyReportSession(
            const ObservationSession& observationSession
        )
            : session(observationSession)
        {
        }

        std::size_t getExposureCount() const noexcept
        {
            return session.size();
        }

        double getTotalExposureSeconds() const noexcept
        {
            return session.getTotalExposureSeconds();
        }

        bool hasGeometricAnalysis() const noexcept
        {
            return geometric.has_value();
        }

        bool hasBrightnessAnalysis() const noexcept
        {
            return brightness.has_value();
        }

        bool isObservationEligible() const noexcept
        {
            return visibility.isFullyEligible();
        }

        std::optional<double>
        getGeometricOverlapSeconds() const
        {
            if (!geometric)
            {
                return std::nullopt;
            }

            return geometric->getTotalInterferenceSeconds();
        }

        std::optional<double>
        getBrightOverlapSeconds() const
        {
            if (!brightness)
            {
                return std::nullopt;
            }

            return brightness->getTotalBrightOverlapSeconds();
        }

        std::optional<double>
        getUnknownOverlapSeconds() const
        {
            if (!brightness)
            {
                return std::nullopt;
            }

            return brightness->getTotalUnknownOverlapSeconds();
        }

        std::optional<double>
        getGeometricInterferencePercentage() const
        {
            if (!geometric)
            {
                return std::nullopt;
            }

            return geometric->getInterferencePercentage();
        }

        std::optional<double>
        getBrightInterferencePercentage() const
        {
            if (!brightness)
            {
                return std::nullopt;
            }

            return brightness->getBrightInterferencePercentage();
        }

        bool hasCompleteCoverage() const noexcept
        {
            if (!geometric ||
                !geometric->hasCompleteCoverage())
            {
                return false;
            }

            if (brightness &&
                !brightness->hasCompleteCoverage())
            {
                return false;
            }

            return true;
        }

        bool hasQualityWarnings() const noexcept
        {
            return
                visibility.usedApproximateModel ||
                !hasCompleteCoverage() ||
                (
                    geometric &&
                    geometric->hasQualityWarnings()
                ) ||
                (
                    brightness &&
                    brightness->hasQualityWarnings()
                );
        }
    };

    // 3. 위성별 방해 통계
    struct AstronomySatelliteStatistics
    {
        int noradId{0};

        std::string satelliteName;

        // 전체 탐색 구간에서 검출된 통과 이벤트
        std::size_t crossingEventCount{0};

        double crossingDurationSeconds{0.0};

        // 분석된 관측 세션의 방해 통계
        std::size_t interferenceIntervalCount{0};

        std::size_t geometricAffectedExposureCount{0};

        std::size_t brightAffectedExposureCount{0};

        double geometricOverlapSeconds{0.0};

        std::optional<double> brightOverlapSeconds;

        std::optional<double> unknownOverlapSeconds;

        std::optional<double> brightestMagnitude;

        std::size_t brightnessEvaluations{0};

        bool hasCrossingAnalysis{false};

        bool geometricAnalysisPerformed{false};

        bool geometricCoverageComplete{false};

        bool brightnessAnalysisPerformed{false};

        bool qualityWarnings{false};

        bool hasGeometricInterference() const noexcept
        {
            return geometricAnalysisPerformed &&
                geometricOverlapSeconds > 0.0;
        }

        bool hasBrightInterference() const noexcept
        {
            return brightnessAnalysisPerformed &&
                brightOverlapSeconds.has_value() &&
                *brightOverlapSeconds > 0.0;
        }

        bool hasUnknownInterference() const noexcept
        {
            return unknownOverlapSeconds.has_value() &&
                *unknownOverlapSeconds > 0.0;
        }
    };

    // 4. 통합 천문 관측 방해 보고서
    struct AstronomyInterferenceReport
    {
        AstronomyReportConfig config;

        AstronomyReportSource source;

        TimeUtils::TimePoint generatedAt{};

        // 관측 대상 및 관측 환경
        AstronomicalTarget target;

        Observer observer;

        FieldOfView fieldOfView;

        ObservationOptimizationRequest request;

        // 분석 대상 위성
        std::vector<int> expectedSatelliteIds;

        // 전체 탐색 범위에서 계산한 FOV 통과 결과
        std::vector<FOVCrossingAnalysisResult> crossingAnalyses;

        // 최적화 결과
        std::optional<ObservationOptimizationResult>
            optimization;

        // 최적화 이전 및 이후 세션
        std::optional<AstronomyReportSession>
            baseline;

        std::optional<AstronomyReportSession>
            recommended;

        // 위성별 통계
        std::vector<AstronomySatelliteStatistics>
            baselineSatelliteStatistics;

        std::vector<AstronomySatelliteStatistics>
            recommendedSatelliteStatistics;

        // 전체 처리 시간
        double crossingAnalysisMilliseconds{0.0};

        double optimizationMilliseconds{0.0};

        double reportAnalysisMilliseconds{0.0};

        double executionMilliseconds{0.0};

        // 모델 및 분석 품질 경고
        std::vector<std::string> qualityWarnings;

        // 5. 생성자
        AstronomyInterferenceReport(
            const AstronomyReportConfig& configuration,
            const AstronomicalTarget& astronomicalTarget,
            const Observer& observationSite,
            const FieldOfView& telescopeFOV,
            const ObservationOptimizationRequest& observationRequest
        )
            : config(configuration),
              generatedAt(TimeUtils::now()),
              target(astronomicalTarget),
              observer(observationSite),
              fieldOfView(telescopeFOV),
              request(observationRequest)
        {
            config.validate();

            if (target.getId() != request.getTargetId())
            {
                throw std::invalid_argument(
                    "Report target ID mismatch."
                );
            }
        }

        // 6. 기본 보고서 정보
        const std::string& getReportId() const noexcept
        {
            return config.reportId;
        }

        const std::string& getReportName() const noexcept
        {
            return config.reportName;
        }

        std::size_t getSatelliteCount() const noexcept
        {
            return expectedSatelliteIds.size();
        }

        std::size_t getAnalyzedSatelliteCount() const noexcept
        {
            return crossingAnalyses.size();
        }

        // 7. 전체 FOV 통과 통계
        std::size_t getTotalCrossingEventCount()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& analysis : crossingAnalyses)
            {
                count += analysis.getEventCount();
            }

            return count;
        }

        std::size_t getTotalCrossingEvaluations()
            const noexcept
        {
            std::size_t count = 0;

            for (const auto& analysis : crossingAnalyses)
            {
                count += analysis.getTotalEvaluations();
            }

            return count;
        }

        double getRawCrossingDurationSeconds()
            const noexcept
        {
            double total = 0.0;

            for (const auto& analysis : crossingAnalyses)
            {
                total += analysis.getTotalDurationSeconds();
            }

            return total;
        }

        // 8. 보고서 분석 상태
        bool hasBaselineAnalysis() const noexcept
        {
            return baseline.has_value();
        }

        bool hasRecommendedAnalysis() const noexcept
        {
            return recommended.has_value();
        }

        bool hasOptimizationResult() const noexcept
        {
            return optimization.has_value();
        }

        bool hasSolution() const noexcept
        {
            return optimization &&
                optimization->hasSolution();
        }

        bool hasImprovement() const noexcept
        {
            return optimization &&
                optimization->hasImprovement();
        }

        bool hasQualityWarnings() const noexcept
        {
            return
                !qualityWarnings.empty() ||
                (
                    baseline &&
                    baseline->hasQualityWarnings()
                ) ||
                (
                    recommended &&
                    recommended->hasQualityWarnings()
                ) ||
                (
                    optimization &&
                    optimization->hasQualityWarnings()
                );
        }

        // 9. 최적화 전후 비교
        std::optional<double>
        getGeometricReductionSeconds() const noexcept
        {
            if (!optimization)
            {
                return std::nullopt;
            }

            return optimization
                ->getGeometricOverlapReductionSeconds();
        }

        std::optional<double>
        getGeometricReductionPercentage() const noexcept
        {
            if (!optimization)
            {
                return std::nullopt;
            }

            return optimization
                ->getGeometricReductionPercentage();
        }

        std::optional<double>
        getBrightReductionSeconds() const noexcept
        {
            if (!optimization)
            {
                return std::nullopt;
            }

            return optimization
                ->getBrightOverlapReductionSeconds();
        }

        std::optional<double>
        getObjectiveImprovementPercentage() const noexcept
        {
            if (!optimization)
            {
                return std::nullopt;
            }

            return optimization
                ->getObjectiveImprovementPercentage();
        }

        std::optional<double>
        getRecommendedDelaySeconds() const noexcept
        {
            if (!optimization)
            {
                return std::nullopt;
            }

            return optimization
                ->getRecommendedDelaySeconds();
        }
    };
}