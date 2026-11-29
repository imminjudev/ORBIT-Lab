#include "astronomy/AstronomyReportGenerator.hpp"
#include "astronomy/ObservationVisibilityAnalyzer.hpp"
#include "astronomy/SatelliteBrightnessCalculator.hpp"
#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        double elapsedMilliseconds(
            Clock::time_point start
        )
        {
            return std::chrono::duration<double, std::milli>(
                Clock::now() - start
            ).count();
        }

        bool nearlyEqual(double a, double b)
        {
            return std::abs(a - b) <=
                1.0e-9 * std::max({
                    1.0, std::abs(a), std::abs(b)
                });
        }
    }

    // ====================================
    // 1. 생성자
    // ====================================

    AstronomyReportGenerator::AstronomyReportGenerator(
        const AstronomyReportConfig& config
    )
        : config_(config)
    {
        config_.validate();

        // 최적화 엔진과 보고서의 분석 설정 통일
        const ObservationScheduleOptimizer optimizer(
            config_.optimizationConfig
        );

        config_.optimizationConfig =
            optimizer.getConfig();
    }

    const AstronomyReportConfig&
    AstronomyReportGenerator::getConfig() const noexcept
    {
        return config_;
    }

    // ====================================
    // 2. 개별 관측 세션 상세 분석
    // ====================================

    AstronomyReportSession
    AstronomyReportGenerator::analyzeSession(
        const AstronomyInterferenceReport& report,
        const ObservationScheduleCandidate& candidate,
        const PropagatorCatalog& propagators,
        const PhotometricCatalog& properties
    ) const
    {
        const auto& config =
            report.config.optimizationConfig;

        // 2-1. 관측 세션 복원
        const auto session = report.request.createSession(
            candidate.startTime
        );

        if (
            session.getEndTime() != candidate.endTime ||
            session.size() != candidate.exposureCount ||
            !nearlyEqual(
                session.getTotalExposureSeconds(),
                candidate.totalExposureSeconds
            )
        )
        {
            throw std::logic_error(
                "Report session configuration mismatch."
            );
        }

        AstronomyReportSession result(session);

        result.candidateIndex =
            candidate.candidateIndex;

        // 2-2. 관측 환경 상세 분석
        const ObservationVisibilityAnalyzer
            visibilityAnalyzer(config);

        result.visibility = visibilityAnalyzer.analyze(
            session,
            report.target,
            report.observer
        );

        // 기존 최적화 결과와 일치하는지 확인
        if (
            result.visibility.targetVisibilitySatisfied !=
                candidate.targetVisibilitySatisfied ||
            result.visibility.darkSkySatisfied !=
                candidate.darkSkySatisfied ||
            !nearlyEqual(
                result.visibility.averageTargetAltitudeDeg,
                candidate.averageTargetAltitudeDeg
            )
        )
        {
            throw std::logic_error(
                "Report visibility result mismatch."
            );
        }

        // 2-3. 기하학적 방해 상세 분석
        //
        // 최적화 과정에서 분석하지 않은 후보는
        // 보고서에서도 미평가 상태로 유지한다.
        if (candidate.geometricAnalysisPerformed)
        {
            const ExposureInterferenceAnalyzer analyzer;

            result.geometric.emplace(
                analyzer.analyze(
                    session,
                    report.crossingAnalyses,
                    report.expectedSatelliteIds
                )
            );

            if (
                !nearlyEqual(
                    result.geometric->getTotalInterferenceSeconds(),
                    candidate.geometricOverlapSeconds
                ) ||
                result.geometric->hasCompleteCoverage() !=
                    candidate.geometricCoverageComplete
            )
            {
                throw std::logic_error(
                    "Report geometric result mismatch."
                );
            }
        }

        // 2-4. 밝기 기반 방해 상세 분석
        if (candidate.brightnessAnalysisPerformed)
        {
            if (!result.geometric)
            {
                throw std::logic_error(
                    "Brightness analysis requires geometry."
                );
            }

            const BrightnessInterferenceAnalyzer analyzer(
                config.brightnessConfig
            );

            result.brightness.emplace(
                analyzer.analyze(
                    *result.geometric,
                    properties,
                    propagators,
                    report.observer
                )
            );

            if (
                !nearlyEqual(
                    result.brightness->getTotalBrightOverlapSeconds(),
                    candidate.brightOverlapSeconds
                ) ||
                !nearlyEqual(
                    result.brightness->getTotalUnknownOverlapSeconds(),
                    candidate.unknownOverlapSeconds
                ) ||
                result.brightness->hasCompleteCoverage() !=
                    candidate.brightnessCoverageComplete
            )
            {
                throw std::logic_error(
                    "Report brightness result mismatch."
                );
            }
        }

        return result;
    }

    // ====================================
    // 3. 분석 품질 경고 수집
    // ====================================

    void AstronomyReportGenerator::collectQualityWarnings(
        AstronomyInterferenceReport& report
    )
    {
        auto& warnings = report.qualityWarnings;

        warnings.clear();

        // 3-1. 공통 모델 한계
        warnings.emplace_back(
            "Visibility is evaluated at discrete sample times."
        );

        warnings.emplace_back(
            "Short satellite crossings may be missed."
        );

        warnings.emplace_back(
            "Predicted interference is not measured image damage."
        );

        warnings.emplace_back(
            "Complete coverage does not guarantee continuous detection."
        );

        // 3-2. FOV 통과 분석 품질
        bool approximateFrame = false;
        bool refinementWarnings = false;
        bool discontinuity = false;

        for (const auto& analysis : report.crossingAnalyses)
        {
            approximateFrame |=
                analysis.usedApproximateFrameTransform;

            refinementWarnings |=
                analysis.hasRefinementWarnings();

            discontinuity |=
                analysis.hasDetectedDiscontinuity();
        }

        if (approximateFrame)
        {
            warnings.emplace_back(
                "Approximate coordinate transformations are used."
            );
        }

        if (refinementWarnings)
        {
            warnings.emplace_back(
                "Some crossing refinements did not fully converge."
            );
        }

        if (discontinuity)
        {
            warnings.emplace_back(
                "Suspected discontinuities exist in crossing events."
            );
        }

        // 3-3. 밝기 모델 한계
        if (
            report.config.optimizationConfig
                .usesBrightnessAnalysis()
        )
        {
            warnings.emplace_back(
                "Satellite brightness uses a Lambertian approximation."
            );

            warnings.emplace_back(
                "Photometric properties may be assumed or estimated."
            );

            warnings.emplace_back(
                "Satellite attitude and specular reflections are not modeled."
            );

            warnings.emplace_back(
                "Brightness thresholds are not calibrated instrument detection limits."
            );

            warnings.emplace_back(
                "Bright and unknown interference intervals may overlap."
            );
        }

        // 3-4. 최적화 결과 품질
        if (report.optimization)
        {
            const auto& optimization =
                *report.optimization;

            if (!optimization.searchCompleted)
            {
                warnings.emplace_back(
                    "The complete search grid was not evaluated."
                );
            }

            if (optimization.candidateLimitReached)
            {
                warnings.emplace_back(
                    "The optimization candidate limit was reached."
                );
            }

            if (optimization.stoppedEarly)
            {
                warnings.emplace_back(
                    "The optimization search stopped early."
                );
            }

            if (
                optimization.config.strategy ==
                    ObservationOptimizationStrategy::GreedySearch
            )
            {
                warnings.emplace_back(
                    "Greedy search may miss better later schedules."
                );
            }

            if (!optimization.hasSolution())
            {
                warnings.emplace_back(
                    "No eligible schedule was found among evaluated candidates."
                );
            }

            if (!optimization.hasEligibleBaseline())
            {
                warnings.emplace_back(
                    "The baseline schedule is unavailable or ineligible."
                );
            }
        }

        // 3-5. 세션별 분석 범위 경고
        if (report.baseline)
        {
            if (!report.baseline->hasCompleteCoverage())
            {
                warnings.emplace_back(
                    "Baseline interference analysis is incomplete or unavailable."
                );
            }
        }
        else
        {
            warnings.emplace_back(
                "Baseline candidate was not evaluated."
            );
        }

        if (
            report.recommended &&
            !report.recommended->hasCompleteCoverage()
        )
        {
            warnings.emplace_back(
                "Recommended interference analysis is incomplete."
            );
        }

        // 3-6. 위성별 미확인 방해 검사
        const auto hasUnknownInterference =
            [](const auto& statistics)
            {
                return std::any_of(
                    statistics.begin(),
                    statistics.end(),
                    [](const auto& satellite)
                    {
                        return satellite.hasUnknownInterference();
                    }
                );
            };

        if (
            hasUnknownInterference(
                report.baselineSatelliteStatistics
            ) ||
            hasUnknownInterference(
                report.recommendedSatelliteStatistics
            )
        )
        {
            warnings.emplace_back(
                "Unknown photometric interference intervals exist."
            );
        }
    }

    // ====================================
    // 4. 통합 보고서 생성
    // ====================================

    AstronomyInterferenceReport
    AstronomyReportGenerator::generate(
        const ObservationOptimizationRequest& request,
        const AstronomicalTarget& target,
        const Observer& observer,
        const FieldOfView& fieldOfView,
        const PropagatorCatalog& propagators,
        const PhotometricCatalog& properties,
        const AstronomyReportSource& source
    ) const
    {
        const auto executionStart = Clock::now();

        if (propagators.empty())
        {
            throw std::invalid_argument(
                "Propagator catalog must not be empty."
            );
        }

        if (target.getId() != request.getTargetId())
        {
            throw std::invalid_argument(
                "Report target ID mismatch."
            );
        }

        AstronomyInterferenceReport report(
            config_,
            target,
            observer,
            fieldOfView,
            request
        );

        report.source = source;

        // ====================================
        // 5. 분석 대상 위성 목록 생성
        // ====================================

        report.expectedSatelliteIds.reserve(
            propagators.size()
        );

        for (const auto& [noradId, propagator] :
             propagators)
        {
            if (
                noradId <= 0 ||
                !propagator.isInitialized()
            )
            {
                throw std::invalid_argument(
                    "Invalid satellite propagator."
                );
            }

            report.expectedSatelliteIds.push_back(
                noradId
            );
        }

        std::sort(
            report.expectedSatelliteIds.begin(),
            report.expectedSatelliteIds.end()
        );

        // 5-1. 측광 데이터 검사
        for (const auto& [noradId, property] :
             properties)
        {
            if (noradId != property.getNoradId())
            {
                throw std::invalid_argument(
                    "Photometric catalog NORAD ID mismatch."
                );
            }
        }

        // ====================================
        // 6. 전체 탐색 범위 FOV 분석
        // ====================================

        const auto crossingStart = Clock::now();

        const auto& optimizationConfig =
            report.config.optimizationConfig;

        const FOVCrossingAnalyzer crossingAnalyzer(
            optimizationConfig.crossingConfig
        );

        report.crossingAnalyses.reserve(
            report.expectedSatelliteIds.size()
        );

        for (const int noradId :
             report.expectedSatelliteIds)
        {
            const auto& propagator =
                propagators.at(noradId);

            auto analysis = crossingAnalyzer.analyze(
                propagator,
                observer,
                target,
                fieldOfView,
                "NORAD-" + std::to_string(noradId),
                request.getEarliestStartTime(),
                request.getLatestEndTime(),
                request.getPositionAngleDeg()
            );

            if (analysis.noradId != noradId)
            {
                throw std::invalid_argument(
                    "Crossing analysis NORAD ID mismatch."
                );
            }

            report.crossingAnalyses.push_back(
                std::move(analysis)
            );
        }

        report.crossingAnalysisMilliseconds =
            elapsedMilliseconds(crossingStart);

        // ====================================
        // 7. 관측 스케줄 최적화
        // ====================================

        const auto optimizationStart = Clock::now();

        const ObservationScheduleOptimizer optimizer(
            optimizationConfig
        );

        const ObservationVisibilityAnalyzer
            visibilityAnalyzer(optimizationConfig);

        const SatelliteBrightnessCalculator
            brightnessCalculator(
                optimizationConfig
                    .brightnessConfig.brightnessConfig
            );

        // 7-1. 관측 환경 평가 함수
        const ObservationScheduleOptimizer::
            VisibilityEvaluator visibilityEvaluator =
            [&](const TimeUtils::TimePoint& time)
            {
                return visibilityAnalyzer.evaluate(
                    target,
                    observer,
                    time
                );
            };

        // 7-2. 위성 밝기 평가 함수
        const ObservationScheduleOptimizer::
            BrightnessEvaluator brightnessEvaluator =
            [&](const SatellitePhotometricProperties& property,
                const TimeUtils::TimePoint& time)
            {
                const auto it = propagators.find(
                    property.getNoradId()
                );

                if (it == propagators.end())
                {
                    throw std::invalid_argument(
                        "Missing satellite propagator."
                    );
                }

                return brightnessCalculator.calculate(
                    it->second,
                    observer,
                    property,
                    time
                );
            };

        // 7-3. 기존 FOV 분석 결과 재사용
        report.optimization.emplace(
            optimizer.optimize(
                request,
                report.crossingAnalyses,
                report.expectedSatelliteIds,
                properties,
                visibilityEvaluator,
                brightnessEvaluator
            )
        );

        report.optimizationMilliseconds =
            elapsedMilliseconds(optimizationStart);

        // ====================================
        // 8. 최적화 이전 관측 세션 분석
        // ====================================

        const auto reportAnalysisStart = Clock::now();

        const auto* baseline =
            report.optimization->getBaselineCandidate();

        if (baseline && baseline->isEvaluated())
        {
            report.baseline.emplace(
                analyzeSession(
                    report,
                    *baseline,
                    propagators,
                    properties
                )
            );

            report.baselineSatelliteStatistics =
                AstronomySatelliteStatisticsCalculator::
                    calculate(
                        report.expectedSatelliteIds,
                        report.crossingAnalyses,
                        *report.baseline
                    );
        }

        // ====================================
        // 9. 추천 관측 세션 분석
        // ====================================

        const auto* best =
            report.optimization->getBestCandidate();

        if (best)
        {
            // 9-1. 기존 세션이 최적이면 결과 재사용
            if (
                report.baseline &&
                baseline &&
                best->candidateIndex ==
                    baseline->candidateIndex
            )
            {
                report.recommended.emplace(
                    *report.baseline
                );

                report.recommendedSatelliteStatistics =
                    report.baselineSatelliteStatistics;
            }
            else
            {
                // 9-2. 추천 세션 별도 상세 분석
                report.recommended.emplace(
                    analyzeSession(
                        report,
                        *best,
                        propagators,
                        properties
                    )
                );

                report.recommendedSatelliteStatistics =
                    AstronomySatelliteStatisticsCalculator::
                        calculate(
                            report.expectedSatelliteIds,
                            report.crossingAnalyses,
                            *report.recommended
                        );
            }
        }

        // ====================================
        // 10. 보고서 품질 경고 및 실행 시간
        // ====================================

        collectQualityWarnings(report);

        report.reportAnalysisMilliseconds =
            elapsedMilliseconds(reportAnalysisStart);

        report.generatedAt = TimeUtils::now();

        report.executionMilliseconds =
            elapsedMilliseconds(executionStart);

        return report;
    }
}