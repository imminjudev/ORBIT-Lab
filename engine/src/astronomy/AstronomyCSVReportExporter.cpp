#include "astronomy/AstronomyCSVReportExporter.hpp"
#include "astronomy/ObservationScheduleScorer.hpp"
#include "astronomy/ObservationScheduleOptimizer.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace orbit
{
    namespace
    {
        using Report = AstronomyInterferenceReport;
        using Session = AstronomyReportSession;

        // ====================================
        // 1. CSV 출력 유틸리티
        // ====================================

        std::string escapeCSV(const std::string& value)
        {
            if (value.find_first_of(",\"\r\n") ==
                std::string::npos)
            {
                return value;
            }

            std::string result = "\"";

            for (const char character : value)
            {
                if (character == '"')
                {
                    result += "\"\"";
                }
                else
                {
                    result += character;
                }
            }

            result += '"';

            return result;
        }

        std::string boolean(bool value)
        {
            return value ? "true" : "false";
        }

        std::string timestamp(
            const TimeUtils::TimePoint& time
        )
        {
            return TimeUtils::toISO8601(time);
        }

        class CSVWriter
        {
        private:
            std::ostream& output_;
            int precision_;

        public:
            CSVWriter(
                std::ostream& output,
                int precision
            )
                : output_(output),
                  precision_(precision)
            {
            }

            std::string number(double value) const
            {
                // Infinity 및 NaN은 빈 필드로 출력
                if (!std::isfinite(value))
                {
                    return "";
                }

                std::ostringstream stream;

                stream.imbue(std::locale::classic());

                stream
                    << std::setprecision(precision_)
                    << value;

                return stream.str();
            }

            std::string optional(
                const std::optional<double>& value
            ) const
            {
                return value ? number(*value) : "";
            }

            void row(
                std::initializer_list<std::string> values
            )
            {
                bool first = true;

                for (const auto& value : values)
                {
                    if (!first)
                    {
                        output_ << ',';
                    }

                    output_ << escapeCSV(value);

                    first = false;
                }

                output_ << "\r\n";

                if (!output_)
                {
                    throw std::runtime_error(
                        "CSV output failed."
                    );
                }
            }
        };

        // 기준 및 추천 세션 순회
        template<typename Function>
        void forEachSession(
            const Report& report,
            Function&& function
        )
        {
            if (report.baseline)
            {
                function("baseline", *report.baseline);
            }

            if (report.recommended)
            {
                function("recommended", *report.recommended);
            }
        }

        // 노출 ID 기반 기하학적 분석 결과 조회
        const ExposureInterferenceResult* findGeometric(
            const Session& session,
            const std::string& exposureId
        )
        {
            if (!session.geometric)
            {
                return nullptr;
            }

            const auto& results =
                session.geometric->exposureResults;

            const auto it = std::find_if(
                results.begin(),
                results.end(),
                [&](const auto& result)
                {
                    return result.getExposureId() ==
                        exposureId;
                }
            );

            return it == results.end() ? nullptr : &*it;
        }

        // 노출 ID 기반 밝기 분석 결과 조회
        const BrightnessInterferenceResult* findBrightness(
            const Session& session,
            const std::string& exposureId
        )
        {
            if (!session.brightness)
            {
                return nullptr;
            }

            const auto& results =
                session.brightness->exposureResults;

            const auto it = std::find_if(
                results.begin(),
                results.end(),
                [&](const auto& result)
                {
                    return result.getExposureId() ==
                        exposureId;
                }
            );

            return it == results.end() ? nullptr : &*it;
        }
    }

    // ====================================
    // 2. 보고서 요약 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeSummary(
        const Report& report,
        std::ostream& output
    )
    {
        report.config.validate();

        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({"section", "metric", "value"});

        const auto& config =
            report.config.optimizationConfig;

        const auto& request = report.request;
        const auto& location = report.observer.getLocation();

        csv.row({"report", "schema_version",
            AstronomyReportConfig::SCHEMA_VERSION});

        csv.row({"report", "report_id", report.getReportId()});
        csv.row({"report", "report_name", report.getReportName()});
        csv.row({"report", "generated_at_utc",
            timestamp(report.generatedAt)});

        // 데이터 출처
        csv.row({"source", "orbit_format", report.source.orbitFormat});
        csv.row({"source", "orbit_file", report.source.orbitFile});
        csv.row({"source", "target_catalog", report.source.targetCatalogFile});
        csv.row({"source", "description", report.source.description});

        // 관측 환경
        csv.row({"target", "target_id", report.target.getId()});
        csv.row({"target", "target_name", report.target.getName()});
        csv.row({"observer", "name", report.observer.getName()});
        csv.row({"observer", "latitude_deg", csv.number(location.latitude)});
        csv.row({"observer", "longitude_deg", csv.number(location.longitude)});
        csv.row({"observer", "altitude_km", csv.number(location.altitude)});

        // 관측 요청
        csv.row({"request", "earliest_start_utc",
            timestamp(request.getEarliestStartTime())});

        csv.row({"request", "latest_end_utc",
            timestamp(request.getLatestEndTime())});

        csv.row({"request", "latest_start_utc",
            timestamp(request.getLatestStartTime())});

        csv.row({"request", "search_window_seconds",
            csv.number(request.getSearchWindowSeconds())});

        csv.row({"request", "session_duration_seconds",
            csv.number(request.getRequiredSessionSeconds())});

        csv.row({"request", "exposure_seconds",
            csv.number(request.getExposureSeconds())});

        csv.row({"request", "gap_seconds",
            csv.number(request.getGapSeconds())});

        csv.row({"request", "exposure_count",
            std::to_string(request.getExposureCount())});

        csv.row({"request", "total_exposure_seconds",
            csv.number(request.getTotalExposureSeconds())});

        csv.row({"request", "position_angle_deg",
            csv.number(request.getPositionAngleDeg())});

        // 최적화 설정
        csv.row({"configuration", "objective",
            ObservationScheduleScorer::objectiveToString(
                config.objective
            )});

        csv.row({"configuration", "strategy",
            ObservationScheduleOptimizer::strategyToString(
                config.strategy
            )});

        csv.row({"configuration", "search_step_seconds",
            csv.number(config.searchStepSeconds)});

        csv.row({"configuration", "visibility_step_seconds",
            csv.number(config.visibilityStepSeconds)});

        csv.row({"configuration", "crossing_step_seconds",
            csv.number(config.crossingConfig.getEffectiveStepSeconds())});

        csv.row({"configuration", "brightness_step_seconds",
            csv.number(config.brightnessConfig.samplingStepSeconds)});

        csv.row({"configuration", "minimum_target_altitude_deg",
            csv.number(config.minimumTargetAltitudeDeg)});

        csv.row({"configuration", "maximum_solar_altitude_deg",
            csv.number(config.maximumSolarAltitudeDeg)});

        csv.row({"configuration", "require_dark_sky",
            boolean(config.requireDarkSky)});

        csv.row({"configuration", "require_complete_coverage",
            boolean(config.requireCompleteCoverage)});

        csv.row({"configuration", "limiting_magnitude",
            csv.number(config.brightnessConfig.brightnessConfig
                .limitingMagnitude)});

        csv.row({"configuration", "geometric_weight",
            csv.number(config.geometricInterferenceWeight)});

        csv.row({"configuration", "brightness_weight",
            csv.number(config.brightInterferenceWeight)});

        csv.row({"configuration", "altitude_weight",
            csv.number(config.targetAltitudeWeight)});

        csv.row({"configuration", "delay_weight",
            csv.number(config.delayWeight)});

        csv.row({"configuration", "unknown_penalty",
            csv.number(config.unknownInterferencePenalty)});

        // 전체 위성 통계
        csv.row({"crossing", "expected_satellite_count",
            std::to_string(report.getSatelliteCount())});

        csv.row({"crossing", "analyzed_satellite_count",
            std::to_string(report.getAnalyzedSatelliteCount())});

        csv.row({"crossing", "event_count",
            std::to_string(report.getTotalCrossingEventCount())});

        csv.row({"crossing", "raw_duration_seconds",
            csv.number(report.getRawCrossingDurationSeconds())});

        csv.row({"crossing", "evaluations",
            std::to_string(report.getTotalCrossingEvaluations())});

        // 최적화 이전 및 이후 세션
        forEachSession(
            report,
            [&](const std::string& role, const Session& session)
            {
                csv.row({role, "start_utc",
                    timestamp(session.session.getStartTime())});

                csv.row({role, "end_utc",
                    timestamp(session.session.getEndTime())});

                csv.row({role, "total_exposure_seconds",
                    csv.number(session.getTotalExposureSeconds())});

                csv.row({role, "geometric_overlap_seconds",
                    csv.optional(session.getGeometricOverlapSeconds())});

                csv.row({role, "geometric_interference_percent",
                    csv.optional(session.getGeometricInterferencePercentage())});

                csv.row({role, "bright_overlap_seconds",
                    csv.optional(session.getBrightOverlapSeconds())});

                csv.row({role, "bright_interference_percent",
                    csv.optional(session.getBrightInterferencePercentage())});

                csv.row({role, "unknown_overlap_seconds",
                    csv.optional(session.getUnknownOverlapSeconds())});

                csv.row({role, "average_target_altitude_deg",
                    csv.number(session.visibility.averageTargetAltitudeDeg)});

                csv.row({role, "observation_eligible",
                    boolean(session.isObservationEligible())});

                csv.row({role, "geometric_analysis_performed",
                    boolean(session.hasGeometricAnalysis())});

                csv.row({role, "brightness_analysis_performed",
                    boolean(session.hasBrightnessAnalysis())});

                csv.row({role, "complete_coverage",
                    boolean(session.hasCompleteCoverage())});

                csv.row({role, "quality_warnings",
                    boolean(session.hasQualityWarnings())});
            }
        );

        // 최적화 결과
        csv.row({"optimization", "solution_found",
            boolean(report.hasSolution())});

        csv.row({"optimization", "improved",
            boolean(report.hasImprovement())});

        if (report.optimization)
        {
            const auto& result = *report.optimization;

            csv.row({"optimization", "search_positions",
                std::to_string(result.totalSearchPositions)});

            csv.row({"optimization", "evaluated_candidates",
                std::to_string(result.getCandidateCount())});

            csv.row({"optimization", "eligible_candidates",
                std::to_string(result.getEligibleCandidateCount())});

            csv.row({"optimization", "rejected_candidates",
                std::to_string(result.getRejectedCandidateCount())});

            csv.row({"optimization", "search_completion_percent",
                csv.number(result.getSearchCompletionRatio() * 100.0)});

            csv.row({"optimization", "exhaustive_completed",
                boolean(result.isExhaustiveSearchCompleted())});

            csv.row({"optimization", "candidate_limit_reached",
                boolean(result.candidateLimitReached)});

            csv.row({"optimization", "stopped_early",
                boolean(result.stoppedEarly)});

            csv.row({"optimization", "visibility_evaluations",
                std::to_string(result.totalVisibilityEvaluations)});

            csv.row({"optimization", "brightness_evaluations",
                std::to_string(result.totalBrightnessEvaluations)});
        }

        // 최적화 전후 비교
        csv.row({"comparison", "geometric_reduction_seconds",
            csv.optional(report.getGeometricReductionSeconds())});

        csv.row({"comparison", "geometric_reduction_percent",
            csv.optional(report.getGeometricReductionPercentage())});

        csv.row({"comparison", "bright_reduction_seconds",
            csv.optional(report.getBrightReductionSeconds())});

        csv.row({"comparison", "objective_improvement_percent",
            csv.optional(report.getObjectiveImprovementPercentage())});

        csv.row({"comparison", "recommended_delay_seconds",
            csv.optional(report.getRecommendedDelaySeconds())});

        // 실행 시간
        csv.row({"performance", "crossing_analysis_ms",
            csv.number(report.crossingAnalysisMilliseconds)});

        csv.row({"performance", "optimization_ms",
            csv.number(report.optimizationMilliseconds)});

        csv.row({"performance", "report_analysis_ms",
            csv.number(report.reportAnalysisMilliseconds)});

        csv.row({"performance", "execution_ms",
            csv.number(report.executionMilliseconds)});

        csv.row({"quality", "warnings_present",
            boolean(report.hasQualityWarnings())});
    }

    // ====================================
    // 3. 위성별 통계 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeSatelliteStatistics(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "session_role",
            "norad_id",
            "satellite_name",
            "crossing_event_count",
            "crossing_duration_seconds",
            "interference_interval_count",
            "geometric_affected_exposures",
            "bright_affected_exposures",
            "geometric_overlap_seconds",
            "bright_overlap_seconds",
            "unknown_overlap_seconds",
            "brightest_magnitude",
            "brightness_evaluations",
            "crossing_analysis_performed",
            "geometric_analysis_performed",
            "geometric_coverage_complete",
            "brightness_analysis_performed",
            "quality_warnings"
        });

        if (!report.config.includeSatelliteStatistics)
        {
            return;
        }

        const auto writeStatistics =
            [&](const std::string& role,
                const std::vector<AstronomySatelliteStatistics>& statistics)
            {
                for (const auto& satellite : statistics)
                {
                    csv.row({
                        role,
                        std::to_string(satellite.noradId),
                        satellite.satelliteName,
                        satellite.hasCrossingAnalysis
                            ? std::to_string(satellite.crossingEventCount)
                            : "",
                        satellite.hasCrossingAnalysis
                            ? csv.number(satellite.crossingDurationSeconds)
                            : "",
                        satellite.geometricAnalysisPerformed
                            ? std::to_string(satellite.interferenceIntervalCount)
                            : "",
                        satellite.geometricAnalysisPerformed
                            ? std::to_string(satellite.geometricAffectedExposureCount)
                            : "",
                        satellite.brightnessAnalysisPerformed
                            ? std::to_string(satellite.brightAffectedExposureCount)
                            : "",
                        satellite.geometricAnalysisPerformed
                            ? csv.number(satellite.geometricOverlapSeconds)
                            : "",
                        csv.optional(satellite.brightOverlapSeconds),
                        csv.optional(satellite.unknownOverlapSeconds),
                        csv.optional(satellite.brightestMagnitude),
                        std::to_string(satellite.brightnessEvaluations),
                        boolean(satellite.hasCrossingAnalysis),
                        boolean(satellite.geometricAnalysisPerformed),
                        boolean(satellite.geometricCoverageComplete),
                        boolean(satellite.brightnessAnalysisPerformed),
                        boolean(satellite.qualityWarnings)
                    });
                }
            };

        writeStatistics(
            "baseline",
            report.baselineSatelliteStatistics
        );

        writeStatistics(
            "recommended",
            report.recommendedSatelliteStatistics
        );
    }

    // ====================================
    // 4. 노출별 통계 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeExposureStatistics(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "session_role",
            "exposure_id",
            "target_id",
            "start_utc",
            "end_utc",
            "duration_seconds",
            "minimum_target_altitude_deg",
            "average_target_altitude_deg",
            "maximum_solar_altitude_deg",
            "observation_eligible",
            "geometric_overlap_seconds",
            "geometric_interference_percent",
            "bright_overlap_seconds",
            "bright_interference_percent",
            "unknown_overlap_seconds",
            "brightest_magnitude",
            "geometric_analysis_performed",
            "brightness_analysis_performed",
            "complete_coverage",
            "quality_warnings"
        });

        if (!report.config.includeExposureStatistics)
        {
            return;
        }

        forEachSession(
            report,
            [&](const std::string& role, const Session& session)
            {
                const auto& exposures =
                    session.session.getExposures();

                const auto& visibilityResults =
                    session.visibility.exposureResults;

                if (exposures.size() != visibilityResults.size())
                {
                    throw std::logic_error(
                        "Visibility exposure count mismatch."
                    );
                }

                for (std::size_t i = 0; i < exposures.size(); ++i)
                {
                    const auto& exposure = exposures[i];
                    const auto& visibility = visibilityResults[i];

                    if (
                        visibility.targetId != exposure.getTargetId() ||
                        visibility.startTime != exposure.getStartTime() ||
                        visibility.endTime != exposure.getEndTime()
                    )
                    {
                        throw std::logic_error(
                            "Visibility exposure mismatch."
                        );
                    }

                    const auto* geometric = findGeometric(
                        session, exposure.getId()
                    );

                    const auto* brightness = findBrightness(
                        session, exposure.getId()
                    );

                    const bool complete =
                        geometric &&
                        geometric->hasCompleteCoverage() &&
                        (!session.brightness ||
                            (brightness &&
                             brightness->hasCompleteCoverage()));

                    const bool warning =
                        visibility.usedApproximateModel ||
                        !complete ||
                        (geometric && geometric->hasQualityWarnings()) ||
                        (brightness && brightness->hasQualityWarnings());

                    csv.row({
                        role,
                        exposure.getId(),
                        exposure.getTargetId(),
                        timestamp(exposure.getStartTime()),
                        timestamp(exposure.getEndTime()),
                        csv.number(exposure.getDurationSeconds()),
                        csv.number(visibility.minimumTargetAltitudeDeg),
                        csv.number(visibility.averageTargetAltitudeDeg),
                        csv.number(visibility.maximumSolarAltitudeDeg),
                        boolean(visibility.isFullyEligible()),
                        geometric
                            ? csv.number(geometric->getMergedOverlapSeconds())
                            : "",
                        geometric
                            ? csv.number(geometric->getInterferencePercentage())
                            : "",
                        brightness
                            ? csv.number(brightness->getBrightOverlapSeconds())
                            : "",
                        brightness
                            ? csv.number(brightness->getBrightInterferencePercentage())
                            : "",
                        brightness
                            ? csv.number(brightness->getUnknownOverlapSeconds())
                            : "",
                        brightness
                            ? csv.optional(brightness->getBrightestMagnitude())
                            : "",
                        boolean(geometric != nullptr),
                        boolean(brightness != nullptr),
                        boolean(complete),
                        boolean(warning)
                    });
                }
            }
        );
    }

    // ====================================
    // 5. FOV 통과 이벤트 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeCrossingEvents(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "norad_id",
            "satellite_name",
            "target_id",
            "event_index",
            "entry_utc",
            "exit_utc",
            "closest_approach_utc",
            "duration_seconds",
            "minimum_angular_separation_deg",
            "closest_approach_range_km",
            "closest_approach_altitude_deg",
            "entry_clipped",
            "exit_clipped",
            "entry_refined",
            "exit_refined",
            "closest_approach_refined",
            "approximate_frame"
        });

        if (!report.config.includeCrossingEvents)
        {
            return;
        }

        for (const auto& analysis : report.crossingAnalyses)
        {
            for (std::size_t i = 0; i < analysis.events.size(); ++i)
            {
                const auto& event = analysis.events[i];

                csv.row({
                    std::to_string(event.noradId),
                    event.satelliteName,
                    event.targetId,
                    std::to_string(i),
                    timestamp(event.getEntryTime()),
                    timestamp(event.getExitTime()),
                    timestamp(event.getClosestApproachTime()),
                    csv.number(event.getDurationSeconds()),
                    csv.number(event.getMinimumAngularSeparationDeg()),
                    csv.number(event.getClosestApproachRangeKm()),
                    csv.number(event.getClosestApproachAltitudeDeg()),
                    boolean(event.entryClipped),
                    boolean(event.exitClipped),
                    boolean(event.entryRefined),
                    boolean(event.exitRefined),
                    boolean(event.closestApproachRefined),
                    boolean(event.usedApproximateFrameTransform)
                });
            }
        }
    }

    // ====================================
    // 6. 방해 시간 구간 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeInterferenceIntervals(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "session_role",
            "exposure_id",
            "target_id",
            "norad_id",
            "interval_type",
            "aggregation",
            "start_utc",
            "end_utc",
            "duration_seconds"
        });

        if (!report.config.includeInterferenceIntervals)
        {
            return;
        }

        forEachSession(
            report,
            [&](const std::string& role, const Session& session)
            {
                const auto writeInterval =
                    [&](const std::string& exposureId,
                        const std::string& targetId,
                        const std::string& noradId,
                        const std::string& type,
                        const std::string& aggregation,
                        const InterferenceTimeSpan& span)
                    {
                        csv.row({
                            role,
                            exposureId,
                            targetId,
                            noradId,
                            type,
                            aggregation,
                            timestamp(span.startTime),
                            timestamp(span.endTime),
                            csv.number(span.getDurationSeconds())
                        });
                    };

                // 기하학적 방해 구간
                if (session.geometric)
                {
                    for (const auto& exposure :
                         session.geometric->exposureResults)
                    {
                        for (const auto& interval :
                             exposure.interferenceIntervals)
                        {
                            writeInterval(
                                exposure.getExposureId(),
                                exposure.getTargetId(),
                                std::to_string(interval.noradId),
                                "geometric",
                                "satellite",
                                interval.span
                            );
                        }

                        for (const auto& span : exposure.mergedIntervals)
                        {
                            writeInterval(
                                exposure.getExposureId(),
                                exposure.getTargetId(),
                                "",
                                "geometric",
                                "merged",
                                span
                            );
                        }
                    }
                }

                // 밝기 및 미확인 방해 구간
                if (session.brightness)
                {
                    for (const auto& exposure :
                         session.brightness->exposureResults)
                    {
                        for (const auto& interval :
                             exposure.intervalResults)
                        {
                            const auto noradId =
                                std::to_string(interval.getNoradId());

                            for (const auto& span : interval.brightIntervals)
                            {
                                writeInterval(
                                    exposure.getExposureId(),
                                    exposure.getTargetId(),
                                    noradId,
                                    "bright",
                                    "satellite",
                                    span
                                );
                            }

                            for (const auto& span : interval.unknownIntervals)
                            {
                                writeInterval(
                                    exposure.getExposureId(),
                                    exposure.getTargetId(),
                                    noradId,
                                    "unknown",
                                    "satellite",
                                    span
                                );
                            }
                        }

                        for (const auto& span : exposure.mergedBrightIntervals)
                        {
                            writeInterval(
                                exposure.getExposureId(),
                                exposure.getTargetId(),
                                "",
                                "bright",
                                "merged",
                                span
                            );
                        }

                        for (const auto& span : exposure.mergedUnknownIntervals)
                        {
                            writeInterval(
                                exposure.getExposureId(),
                                exposure.getTargetId(),
                                "",
                                "unknown",
                                "merged",
                                span
                            );
                        }
                    }
                }
            }
        );
    }

    // ====================================
    // 7. 최적화 후보 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeOptimizationCandidates(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "candidate_index",
            "rank",
            "start_utc",
            "end_utc",
            "delay_seconds",
            "total_exposure_seconds",
            "average_target_altitude_deg",
            "maximum_solar_altitude_deg",
            "geometric_overlap_seconds",
            "bright_overlap_seconds",
            "unknown_overlap_seconds",
            "geometric_penalty",
            "brightness_penalty",
            "altitude_penalty",
            "delay_penalty",
            "unknown_penalty",
            "objective_cost",
            "status",
            "eligible",
            "baseline",
            "recommended",
            "geometric_analysis_performed",
            "brightness_analysis_performed",
            "complete_coverage",
            "visibility_evaluations",
            "brightness_evaluations",
            "evaluation_ms"
        });

        if (!report.config.includeOptimizationCandidates ||
            !report.optimization)
        {
            return;
        }

        const auto& optimization = *report.optimization;
        const auto* best = optimization.getBestCandidate();

        for (const auto& candidate : optimization.candidates)
        {
            csv.row({
                std::to_string(candidate.candidateIndex),
                candidate.rank > 0
                    ? std::to_string(candidate.rank)
                    : "",
                timestamp(candidate.startTime),
                timestamp(candidate.endTime),
                csv.number(candidate.delaySeconds),
                csv.number(candidate.totalExposureSeconds),
                csv.number(candidate.averageTargetAltitudeDeg),
                csv.number(candidate.maximumSolarAltitudeDeg),
                candidate.geometricAnalysisPerformed
                    ? csv.number(candidate.geometricOverlapSeconds)
                    : "",
                candidate.brightnessAnalysisPerformed
                    ? csv.number(candidate.brightOverlapSeconds)
                    : "",
                candidate.brightnessAnalysisPerformed
                    ? csv.number(candidate.unknownOverlapSeconds)
                    : "",
                candidate.geometricAnalysisPerformed
                    ? csv.number(candidate.geometricPenalty)
                    : "",
                candidate.brightnessAnalysisPerformed
                    ? csv.number(candidate.brightnessPenalty)
                    : "",
                csv.number(candidate.altitudePenalty),
                csv.number(candidate.delayPenalty),
                csv.number(candidate.unknownPenalty),
                csv.number(candidate.objectiveCost),
                ObservationScheduleScorer::statusToString(candidate.status),
                boolean(candidate.isEligible()),
                boolean(candidate.isBaseline()),
                boolean(best &&
                    best->candidateIndex == candidate.candidateIndex),
                boolean(candidate.geometricAnalysisPerformed),
                boolean(candidate.brightnessAnalysisPerformed),
                boolean(candidate.hasCompleteCoverage()),
                std::to_string(candidate.visibilityEvaluations),
                std::to_string(candidate.brightnessEvaluations),
                csv.number(candidate.evaluationMilliseconds)
            });
        }
    }

    // ====================================
    // 8. 추천 관측 스케줄 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeRecommendedSchedule(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "exposure_index",
            "exposure_id",
            "target_id",
            "start_utc",
            "end_utc",
            "duration_seconds"
        });

        if (!report.config.includeRecommendedSchedule ||
            !report.recommended)
        {
            return;
        }

        const auto& exposures =
            report.recommended->session.getExposures();

        for (std::size_t i = 0; i < exposures.size(); ++i)
        {
            const auto& exposure = exposures[i];

            csv.row({
                std::to_string(i),
                exposure.getId(),
                exposure.getTargetId(),
                timestamp(exposure.getStartTime()),
                timestamp(exposure.getEndTime()),
                csv.number(exposure.getDurationSeconds())
            });
        }
    }

    // ====================================
    // 9. 품질 경고 CSV
    // ====================================

    void AstronomyCSVReportExporter::writeQualityWarnings(
        const Report& report,
        std::ostream& output
    )
    {
        CSVWriter csv(output, report.config.numericPrecision);

        csv.row({
            "warning_index",
            "message"
        });

        if (!report.config.includeQualityWarnings)
        {
            return;
        }

        for (std::size_t i = 0;
             i < report.qualityWarnings.size(); ++i)
        {
            csv.row({
                std::to_string(i),
                report.qualityWarnings[i]
            });
        }
    }

    // ====================================
    // 10. 전체 CSV 보고서 내보내기
    // ====================================

    void AstronomyCSVReportExporter::exportToDirectory(
        const Report& report,
        const std::filesystem::path& directory
    )
    {
        report.config.validate();

        if (directory.empty())
        {
            throw std::invalid_argument(
                "CSV output directory must not be empty."
            );
        }

        std::filesystem::create_directories(directory);

        const auto exportFile =
            [&](const std::string& filename, auto writer)
            {
                const auto path = directory / filename;

                std::ofstream output(
                    path,
                    std::ios::out |
                    std::ios::binary |
                    std::ios::trunc
                );

                if (!output.is_open())
                {
                    throw std::runtime_error(
                        "Failed to open CSV file: " +
                        path.string()
                    );
                }

                writer(report, output);

                output.close();

                if (!output)
                {
                    throw std::runtime_error(
                        "Failed to write CSV file: " +
                        path.string()
                    );
                }
            };

        exportFile(
            "summary.csv",
            writeSummary
        );

        exportFile(
            "satellite_statistics.csv",
            writeSatelliteStatistics
        );

        exportFile(
            "exposure_statistics.csv",
            writeExposureStatistics
        );

        exportFile(
            "crossing_events.csv",
            writeCrossingEvents
        );

        exportFile(
            "interference_intervals.csv",
            writeInterferenceIntervals
        );

        exportFile(
            "optimization_candidates.csv",
            writeOptimizationCandidates
        );

        exportFile(
            "recommended_schedule.csv",
            writeRecommendedSchedule
        );

        exportFile(
            "quality_warnings.csv",
            writeQualityWarnings
        );
    }
}