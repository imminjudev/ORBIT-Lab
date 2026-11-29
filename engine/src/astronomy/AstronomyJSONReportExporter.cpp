#include "astronomy/AstronomyJSONReportExporter.hpp"
#include "astronomy/ObservationScheduleScorer.hpp"
#include "astronomy/ObservationScheduleOptimizer.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace orbit
{
    namespace
    {
        using Report = AstronomyInterferenceReport;
        using Session = AstronomyReportSession;

        // ====================================
        // 1. JSON Writer
        // ====================================

        class JSONWriter
        {
        private:
            std::ostream& output_;
            bool pretty_;
            int precision_;

            std::vector<bool> first_;

            void indent(std::size_t depth)
            {
                if (pretty_)
                {
                    output_ << '\n'
                        << std::string(depth * 2, ' ');
                }
            }

            void writeString(const std::string& value)
            {
                static constexpr char HEX[] =
                    "0123456789abcdef";

                output_ << '"';

                for (const unsigned char character : value)
                {
                    switch (character)
                    {
                    case '"':
                        output_ << "\\\"";
                        break;

                    case '\\':
                        output_ << "\\\\";
                        break;

                    case '\n':
                        output_ << "\\n";
                        break;

                    case '\r':
                        output_ << "\\r";
                        break;

                    case '\t':
                        output_ << "\\t";
                        break;

                    case '\b':
                        output_ << "\\b";
                        break;

                    case '\f':
                        output_ << "\\f";
                        break;

                    default:
                        if (character < 0x20)
                        {
                            output_
                                << "\\u00"
                                << HEX[character >> 4]
                                << HEX[character & 0x0F];
                        }
                        else
                        {
                            output_ << static_cast<char>(
                                character
                            );
                        }

                        break;
                    }
                }

                output_ << '"';
            }

            void prefix(const char* key)
            {
                if (!first_.empty())
                {
                    if (!first_.back())
                    {
                        output_ << ',';
                    }

                    first_.back() = false;

                    indent(first_.size());
                }

                if (key != nullptr)
                {
                    writeString(key);

                    output_ << ':';

                    if (pretty_)
                    {
                        output_ << ' ';
                    }
                }
            }

            template<typename Function>
            void container(
                const char* key,
                char opening,
                char closing,
                Function function
            )
            {
                prefix(key);

                output_ << opening;

                first_.push_back(true);

                function();

                const bool empty = first_.back();

                first_.pop_back();

                if (!empty)
                {
                    indent(first_.size());
                }

                output_ << closing;
            }

        public:
            JSONWriter(
                std::ostream& output,
                bool pretty,
                int precision
            )
                : output_(output),
                  pretty_(pretty),
                  precision_(precision)
            {
            }

            template<typename Function>
            void object(
                const char* key,
                Function function
            )
            {
                container(key, '{', '}', function);
            }

            template<typename Function>
            void array(
                const char* key,
                Function function
            )
            {
                container(key, '[', ']', function);
            }

            void null(const char* key)
            {
                prefix(key);

                output_ << "null";
            }

            void text(
                const char* key,
                const std::string& value
            )
            {
                prefix(key);

                writeString(value);
            }

            void boolean(
                const char* key,
                bool value
            )
            {
                prefix(key);

                output_ << (value ? "true" : "false");
            }

            template<typename Integer>
            void integer(
                const char* key,
                Integer value
            )
            {
                static_assert(
                    std::is_integral_v<Integer> &&
                    !std::is_same_v<Integer, bool>
                );

                prefix(key);

                output_ << std::to_string(value);
            }

            void number(
                const char* key,
                double value
            )
            {
                if (!std::isfinite(value))
                {
                    null(key);
                    return;
                }

                std::ostringstream stream;

                stream.imbue(std::locale::classic());

                stream
                    << std::setprecision(precision_)
                    << value;

                prefix(key);

                output_ << stream.str();
            }

            void optional(
                const char* key,
                const std::optional<double>& value
            )
            {
                if (value)
                {
                    number(key, *value);
                }
                else
                {
                    null(key);
                }
            }

            void optionalIndex(
                const char* key,
                const std::optional<std::size_t>& value
            )
            {
                if (value)
                {
                    integer(key, *value);
                }
                else
                {
                    null(key);
                }
            }

            void timestamp(
                const char* key,
                const TimeUtils::TimePoint& time
            )
            {
                text(key, TimeUtils::toISO8601(time));
            }

            void finish()
            {
                if (pretty_)
                {
                    output_ << '\n';
                }

                if (!output_)
                {
                    throw std::runtime_error(
                        "JSON output failed."
                    );
                }
            }
        };

        // ====================================
        // 2. Time Span
        // ====================================

        void writeSpan(
            JSONWriter& json,
            const InterferenceTimeSpan& span
        )
        {
            json.object(nullptr, [&]()
            {
                json.timestamp("startUtc", span.startTime);
                json.timestamp("endUtc", span.endTime);
                json.number(
                    "durationSeconds",
                    span.getDurationSeconds()
                );
            });
        }

        void writeSpans(
            JSONWriter& json,
            const char* key,
            const std::vector<InterferenceTimeSpan>& spans
        )
        {
            json.array(key, [&]()
            {
                for (const auto& span : spans)
                {
                    writeSpan(json, span);
                }
            });
        }

        // ====================================
        // 3. Report Metadata
        // ====================================

        void writeMetadata(
            JSONWriter& json,
            const Report& report
        )
        {
            json.text(
                "schemaVersion",
                AstronomyReportConfig::SCHEMA_VERSION
            );

            json.text("reportId", report.getReportId());
            json.text("reportName", report.getReportName());

            json.timestamp(
                "generatedAtUtc",
                report.generatedAt
            );

            json.object("source", [&]()
            {
                json.text(
                    "orbitFormat",
                    report.source.orbitFormat
                );

                json.text(
                    "orbitFile",
                    report.source.orbitFile
                );

                json.text(
                    "targetCatalogFile",
                    report.source.targetCatalogFile
                );

                json.text(
                    "description",
                    report.source.description
                );
            });

            json.object("target", [&]()
            {
                json.text("id", report.target.getId());
                json.text("name", report.target.getName());
            });

            const auto& location =
                report.observer.getLocation();

            json.object("observer", [&]()
            {
                json.text("name", report.observer.getName());

                json.number(
                    "latitudeDeg",
                    location.latitude
                );

                json.number(
                    "longitudeDeg",
                    location.longitude
                );

                json.number(
                    "altitudeKm",
                    location.altitude
                );
            });

            json.array("expectedSatelliteIds", [&]()
            {
                for (const int id : report.expectedSatelliteIds)
                {
                    json.integer(nullptr, id);
                }
            });
        }

        // ====================================
        // 4. Observation Request
        // ====================================

        void writeRequest(
            JSONWriter& json,
            const Report& report
        )
        {
            const auto& request = report.request;

            json.object("request", [&]()
            {
                json.text(
                    "targetId",
                    request.getTargetId()
                );

                json.timestamp(
                    "earliestStartUtc",
                    request.getEarliestStartTime()
                );

                json.timestamp(
                    "latestEndUtc",
                    request.getLatestEndTime()
                );

                json.timestamp(
                    "latestStartUtc",
                    request.getLatestStartTime()
                );

                json.number(
                    "searchWindowSeconds",
                    request.getSearchWindowSeconds()
                );

                json.number(
                    "sessionDurationSeconds",
                    request.getRequiredSessionSeconds()
                );

                json.number(
                    "exposureSeconds",
                    request.getExposureSeconds()
                );

                json.number(
                    "gapSeconds",
                    request.getGapSeconds()
                );

                json.integer(
                    "exposureCount",
                    request.getExposureCount()
                );

                json.number(
                    "totalExposureSeconds",
                    request.getTotalExposureSeconds()
                );

                json.number(
                    "maximumDelaySeconds",
                    request.getMaximumDelaySeconds()
                );

                json.number(
                    "positionAngleDeg",
                    request.getPositionAngleDeg()
                );
            });
        }

        // ====================================
        // 5. Optimization Configuration
        // ====================================

        void writeConfiguration(
            JSONWriter& json,
            const Report& report
        )
        {
            const auto& config =
                report.config.optimizationConfig;

            const auto& brightness =
                config.brightnessConfig.brightnessConfig;

            json.object("configuration", [&]()
            {
                json.text(
                    "objective",
                    ObservationScheduleScorer::
                        objectiveToString(config.objective)
                );

                json.text(
                    "strategy",
                    ObservationScheduleOptimizer::
                        strategyToString(config.strategy)
                );

                json.number(
                    "searchStepSeconds",
                    config.searchStepSeconds
                );

                json.number(
                    "visibilityStepSeconds",
                    config.visibilityStepSeconds
                );

                json.integer(
                    "maxCandidates",
                    config.maxCandidates
                );

                json.integer(
                    "maxVisibilityEvaluations",
                    config.maxVisibilityEvaluations
                );

                json.number(
                    "minimumTargetAltitudeDeg",
                    config.minimumTargetAltitudeDeg
                );

                json.number(
                    "maximumSolarAltitudeDeg",
                    config.maximumSolarAltitudeDeg
                );

                json.boolean(
                    "requireDarkSky",
                    config.requireDarkSky
                );

                json.boolean(
                    "requireCompleteCoverage",
                    config.requireCompleteCoverage
                );

                json.number(
                    "maximumGeometricInterferenceRatio",
                    config.maximumGeometricInterferenceRatio
                );

                json.number(
                    "maximumBrightInterferenceRatio",
                    config.maximumBrightInterferenceRatio
                );

                json.number(
                    "maximumUnknownInterferenceRatio",
                    config.maximumUnknownInterferenceRatio
                );

                json.number(
                    "scoreTolerance",
                    config.scoreTolerance
                );

                json.object("weights", [&]()
                {
                    json.number(
                        "geometric",
                        config.geometricInterferenceWeight
                    );

                    json.number(
                        "brightness",
                        config.brightInterferenceWeight
                    );

                    json.number(
                        "altitude",
                        config.targetAltitudeWeight
                    );

                    json.number(
                        "delay",
                        config.delayWeight
                    );

                    json.number(
                        "unknownPenalty",
                        config.unknownInterferencePenalty
                    );
                });

                json.object("crossing", [&]()
                {
                    json.number(
                        "stepSeconds",
                        config.crossingConfig.stepSeconds
                    );

                    json.number(
                        "effectiveStepSeconds",
                        config.crossingConfig
                            .getEffectiveStepSeconds()
                    );

                    json.number(
                        "timeToleranceSeconds",
                        config.crossingConfig
                            .timeToleranceSeconds
                    );

                    json.number(
                        "minimumTargetAltitudeDeg",
                        config.crossingConfig
                            .minimumTargetAltitudeDeg
                    );
                });

                json.object("brightness", [&]()
                {
                    json.boolean(
                        "enabled",
                        config.usesBrightnessAnalysis()
                    );

                    json.number(
                        "samplingStepSeconds",
                        config.brightnessConfig
                            .samplingStepSeconds
                    );

                    json.integer(
                        "maxEvaluations",
                        config.brightnessConfig
                            .maxEvaluations
                    );

                    json.boolean(
                        "requirePhotometricProperties",
                        config.brightnessConfig
                            .requirePhotometricProperties
                    );

                    json.number(
                        "limitingMagnitude",
                        brightness.limitingMagnitude
                    );

                    json.number(
                        "solarApparentMagnitude",
                        brightness.solarApparentMagnitude
                    );

                    json.boolean(
                        "applyAtmosphericExtinction",
                        brightness.applyAtmosphericExtinction
                    );

                    json.number(
                        "extinctionCoefficient",
                        brightness.extinctionCoefficient
                    );

                    json.number(
                        "minimumSatelliteAltitudeDeg",
                        brightness.minimumSatelliteAltitudeDeg
                    );

                    json.boolean(
                        "requireDarkSky",
                        brightness.requireDarkSky
                    );
                });
            });
        }

        // ====================================
        // 6. Satellite Statistics
        // ====================================

        void writeSatelliteStatistics(
            JSONWriter& json,
            const std::vector<AstronomySatelliteStatistics>& statistics
        )
        {
            json.array("satelliteStatistics", [&]()
            {
                for (const auto& satellite : statistics)
                {
                    json.object(nullptr, [&]()
                    {
                        json.integer(
                            "noradId",
                            satellite.noradId
                        );

                        json.text(
                            "satelliteName",
                            satellite.satelliteName
                        );

                        json.boolean(
                            "hasCrossingAnalysis",
                            satellite.hasCrossingAnalysis
                        );

                        if (satellite.hasCrossingAnalysis)
                        {
                            json.integer(
                                "crossingEventCount",
                                satellite.crossingEventCount
                            );

                            json.number(
                                "crossingDurationSeconds",
                                satellite.crossingDurationSeconds
                            );
                        }
                        else
                        {
                            json.null("crossingEventCount");
                            json.null("crossingDurationSeconds");
                        }

                        if (satellite.geometricAnalysisPerformed)
                        {
                            json.integer(
                                "interferenceIntervalCount",
                                satellite.interferenceIntervalCount
                            );

                            json.integer(
                                "geometricAffectedExposureCount",
                                satellite.geometricAffectedExposureCount
                            );

                            json.number(
                                "geometricOverlapSeconds",
                                satellite.geometricOverlapSeconds
                            );
                        }
                        else
                        {
                            json.null("interferenceIntervalCount");
                            json.null("geometricAffectedExposureCount");
                            json.null("geometricOverlapSeconds");
                        }

                        if (satellite.brightnessAnalysisPerformed)
                        {
                            json.integer(
                                "brightAffectedExposureCount",
                                satellite.brightAffectedExposureCount
                            );
                        }
                        else
                        {
                            json.null("brightAffectedExposureCount");
                        }

                        json.optional(
                            "brightOverlapSeconds",
                            satellite.brightOverlapSeconds
                        );

                        json.optional(
                            "unknownOverlapSeconds",
                            satellite.unknownOverlapSeconds
                        );

                        json.optional(
                            "brightestMagnitude",
                            satellite.brightestMagnitude
                        );

                        json.integer(
                            "brightnessEvaluations",
                            satellite.brightnessEvaluations
                        );

                        json.boolean(
                            "geometricAnalysisPerformed",
                            satellite.geometricAnalysisPerformed
                        );

                        json.boolean(
                            "brightnessAnalysisPerformed",
                            satellite.brightnessAnalysisPerformed
                        );

                        json.boolean(
                            "geometricCoverageComplete",
                            satellite.geometricCoverageComplete
                        );

                        json.boolean(
                            "qualityWarnings",
                            satellite.qualityWarnings
                        );
                    });
                }
            });
        }

        // ====================================
        // 7. FOV Crossing Analysis
        // ====================================

        void writeCrossingAnalysis(
            JSONWriter& json,
            const Report& report
        )
        {
            json.object("crossingAnalysis", [&]()
            {
                json.integer(
                    "expectedSatelliteCount",
                    report.getSatelliteCount()
                );

                json.integer(
                    "analyzedSatelliteCount",
                    report.getAnalyzedSatelliteCount()
                );

                json.integer(
                    "totalEventCount",
                    report.getTotalCrossingEventCount()
                );

                json.number(
                    "rawCrossingDurationSeconds",
                    report.getRawCrossingDurationSeconds()
                );

                json.integer(
                    "totalEvaluations",
                    report.getTotalCrossingEvaluations()
                );

                json.array("satellites", [&]()
                {
                    for (const auto& analysis :
                         report.crossingAnalyses)
                    {
                        json.object(nullptr, [&]()
                        {
                            json.integer(
                                "noradId",
                                analysis.noradId
                            );

                            json.text(
                                "satelliteName",
                                analysis.satelliteName
                            );

                            json.text(
                                "targetId",
                                analysis.targetId
                            );

                            json.timestamp(
                                "startUtc",
                                analysis.startTime
                            );

                            json.timestamp(
                                "endUtc",
                                analysis.endTime
                            );

                            json.integer(
                                "eventCount",
                                analysis.getEventCount()
                            );

                            json.number(
                                "durationSeconds",
                                analysis.getTotalDurationSeconds()
                            );

                            json.integer(
                                "samplingEvaluations",
                                analysis.samplingEvaluations
                            );

                            json.integer(
                                "refinementEvaluations",
                                analysis.refinementEvaluations
                            );

                            json.number(
                                "maximumSampleGapSeconds",
                                analysis.maximumSampleGapSeconds
                            );

                            json.boolean(
                                "approximateFrame",
                                analysis.usedApproximateFrameTransform
                            );

                            json.boolean(
                                "refinementWarnings",
                                analysis.hasRefinementWarnings()
                            );

                            json.boolean(
                                "suspectedDiscontinuity",
                                analysis.hasDetectedDiscontinuity()
                            );

                            if (!report.config.includeCrossingEvents)
                            {
                                return;
                            }

                            json.array("events", [&]()
                            {
                                for (std::size_t i = 0;
                                     i < analysis.events.size(); ++i)
                                {
                                    const auto& event =
                                        analysis.events[i];

                                    json.object(nullptr, [&]()
                                    {
                                        json.integer("eventIndex", i);

                                        json.timestamp(
                                            "entryUtc",
                                            event.getEntryTime()
                                        );

                                        json.timestamp(
                                            "exitUtc",
                                            event.getExitTime()
                                        );

                                        json.timestamp(
                                            "closestApproachUtc",
                                            event.getClosestApproachTime()
                                        );

                                        json.number(
                                            "durationSeconds",
                                            event.getDurationSeconds()
                                        );

                                        json.number(
                                            "minimumAngularSeparationDeg",
                                            event.getMinimumAngularSeparationDeg()
                                        );

                                        json.boolean(
                                            "entryClipped",
                                            event.entryClipped
                                        );

                                        json.boolean(
                                            "exitClipped",
                                            event.exitClipped
                                        );

                                        json.boolean(
                                            "entryRefined",
                                            event.entryRefined
                                        );

                                        json.boolean(
                                            "exitRefined",
                                            event.exitRefined
                                        );

                                        json.boolean(
                                            "closestApproachRefined",
                                            event.closestApproachRefined
                                        );
                                    });
                                }
                            });
                        });
                    }
                });
            });
        }

        // ====================================
        // 8. Geometric Interference
        // ====================================

        void writeGeometric(
            JSONWriter& json,
            const ExposureInterferenceResult* geometric,
            bool includeIntervals
        )
        {
            if (geometric == nullptr)
            {
                json.null("geometric");
                return;
            }

            json.object("geometric", [&]()
            {
                json.integer(
                    "interferenceCount",
                    geometric->getInterferenceCount()
                );

                json.integer(
                    "interferingSatelliteCount",
                    geometric->getInterferingSatelliteCount()
                );

                json.number(
                    "rawOverlapSeconds",
                    geometric->getRawOverlapSeconds()
                );

                json.number(
                    "mergedOverlapSeconds",
                    geometric->getMergedOverlapSeconds()
                );

                json.number(
                    "interferencePercentage",
                    geometric->getInterferencePercentage()
                );

                json.boolean(
                    "completeCoverage",
                    geometric->hasCompleteCoverage()
                );

                json.boolean(
                    "qualityWarnings",
                    geometric->hasQualityWarnings()
                );

                json.array("coverage", [&]()
                {
                    for (const auto& coverage :
                         geometric->coverage)
                    {
                        json.object(nullptr, [&]()
                        {
                            json.integer(
                                "noradId",
                                coverage.noradId
                            );

                            json.boolean(
                                "hasAnalysis",
                                coverage.hasAnalysis()
                            );

                            json.number(
                                "coveredDurationSeconds",
                                coverage.getCoveredDurationSeconds()
                            );

                            json.boolean(
                                "complete",
                                coverage.coversEntireExposure(
                                    geometric->exposure
                                )
                            );
                        });
                    }
                });

                if (!includeIntervals)
                {
                    return;
                }

                json.array("intervals", [&]()
                {
                    for (const auto& interval :
                         geometric->interferenceIntervals)
                    {
                        json.object(nullptr, [&]()
                        {
                            json.integer(
                                "noradId",
                                interval.noradId
                            );

                            json.text(
                                "satelliteName",
                                interval.satelliteName
                            );

                            json.timestamp(
                                "startUtc",
                                interval.getStartTime()
                            );

                            json.timestamp(
                                "endUtc",
                                interval.getEndTime()
                            );

                            json.number(
                                "durationSeconds",
                                interval.getDurationSeconds()
                            );

                            json.integer(
                                "sourceAnalysisIndex",
                                interval.sourceAnalysisIndex
                            );

                            json.integer(
                                "sourceEventIndex",
                                interval.sourceEventIndex
                            );

                            json.boolean(
                                "clippedByExposure",
                                interval.isClippedByExposure()
                            );

                            json.boolean(
                                "qualityWarnings",
                                interval.hasQualityWarnings()
                            );
                        });
                    }
                });

                writeSpans(
                    json,
                    "mergedIntervals",
                    geometric->mergedIntervals
                );
            });
        }

        // ====================================
        // 9. Brightness Interference
        // ====================================

        void writeBrightness(
            JSONWriter& json,
            const BrightnessInterferenceResult* brightness,
            bool includeIntervals
        )
        {
            if (brightness == nullptr)
            {
                json.null("brightness");
                return;
            }

            json.object("brightness", [&]()
            {
                json.number(
                    "brightOverlapSeconds",
                    brightness->getBrightOverlapSeconds()
                );

                json.number(
                    "unknownOverlapSeconds",
                    brightness->getUnknownOverlapSeconds()
                );

                json.number(
                    "interferencePercentage",
                    brightness->getBrightInterferencePercentage()
                );

                json.optional(
                    "brightestMagnitude",
                    brightness->getBrightestMagnitude()
                );

                json.integer(
                    "evaluations",
                    brightness->totalEvaluations
                );

                json.boolean(
                    "completeCoverage",
                    brightness->hasCompleteCoverage()
                );

                json.boolean(
                    "qualityWarnings",
                    brightness->hasQualityWarnings()
                );

                if (!includeIntervals)
                {
                    return;
                }

                json.array("intervals", [&]()
                {
                    for (const auto& interval :
                         brightness->intervalResults)
                    {
                        json.object(nullptr, [&]()
                        {
                            json.integer(
                                "noradId",
                                interval.getNoradId()
                            );

                            json.boolean(
                                "hasPhotometricProperties",
                                interval.hasPhotometricProperties
                            );

                            json.integer(
                                "evaluations",
                                interval.evaluations
                            );

                            json.optional(
                                "brightestMagnitude",
                                interval.brightestMagnitude
                            );

                            writeSpans(
                                json,
                                "brightIntervals",
                                interval.brightIntervals
                            );

                            writeSpans(
                                json,
                                "unknownIntervals",
                                interval.unknownIntervals
                            );
                        });
                    }
                });

                writeSpans(
                    json,
                    "mergedBrightIntervals",
                    brightness->mergedBrightIntervals
                );

                writeSpans(
                    json,
                    "mergedUnknownIntervals",
                    brightness->mergedUnknownIntervals
                );
            });
        }

        // ====================================
        // 10. Exposure Statistics
        // ====================================

        void writeExposures(
            JSONWriter& json,
            const Report& report,
            const Session& session
        )
        {
            const auto& exposures =
                session.session.getExposures();

            const auto& visibility =
                session.visibility.exposureResults;

            if (
                exposures.size() != visibility.size() ||
                (session.geometric &&
                 session.geometric->exposureResults.size() !=
                    exposures.size()) ||
                (session.brightness &&
                 session.brightness->exposureResults.size() !=
                    exposures.size())
            )
            {
                throw std::logic_error(
                    "Report exposure result count mismatch."
                );
            }

            json.array("exposures", [&]()
            {
                for (std::size_t i = 0;
                     i < exposures.size(); ++i)
                {
                    const auto& exposure = exposures[i];
                    const auto& sample = visibility[i];

                    const auto* geometric =
                        session.geometric
                            ? &session.geometric->exposureResults[i]
                            : nullptr;

                    const auto* brightness =
                        session.brightness
                            ? &session.brightness->exposureResults[i]
                            : nullptr;

                    if (
                        sample.targetId != exposure.getTargetId() ||
                        sample.startTime != exposure.getStartTime() ||
                        sample.endTime != exposure.getEndTime() ||
                        (geometric &&
                         geometric->getExposureId() != exposure.getId()) ||
                        (brightness &&
                         brightness->getExposureId() != exposure.getId())
                    )
                    {
                        throw std::logic_error(
                            "Report exposure identity mismatch."
                        );
                    }

                    json.object(nullptr, [&]()
                    {
                        json.integer("exposureIndex", i);

                        json.text(
                            "exposureId",
                            exposure.getId()
                        );

                        json.text(
                            "targetId",
                            exposure.getTargetId()
                        );

                        json.timestamp(
                            "startUtc",
                            exposure.getStartTime()
                        );

                        json.timestamp(
                            "endUtc",
                            exposure.getEndTime()
                        );

                        json.number(
                            "durationSeconds",
                            exposure.getDurationSeconds()
                        );

                        if (report.config.includeExposureStatistics)
                        {
                            json.object("visibility", [&]()
                            {
                                json.number(
                                    "minimumTargetAltitudeDeg",
                                    sample.minimumTargetAltitudeDeg
                                );

                                json.number(
                                    "averageTargetAltitudeDeg",
                                    sample.averageTargetAltitudeDeg
                                );

                                json.number(
                                    "maximumTargetAltitudeDeg",
                                    sample.maximumTargetAltitudeDeg
                                );

                                json.number(
                                    "maximumSolarAltitudeDeg",
                                    sample.maximumSolarAltitudeDeg
                                );

                                json.boolean(
                                    "eligible",
                                    sample.isFullyEligible()
                                );

                                json.integer(
                                    "evaluations",
                                    sample.evaluations
                                );

                                json.number(
                                    "eligibleDurationSeconds",
                                    sample.eligibleDurationSeconds
                                );

                                json.number(
                                    "maximumSampleGapSeconds",
                                    sample.maximumSampleGapSeconds
                                );

                                writeSpans(
                                    json,
                                    "eligibleWindows",
                                    sample.eligibleWindows
                                );
                            });
                        }

                        writeGeometric(
                            json,
                            geometric,
                            report.config.includeInterferenceIntervals
                        );

                        writeBrightness(
                            json,
                            brightness,
                            report.config.includeInterferenceIntervals
                        );
                    });
                }
            });
        }

        // ====================================
        // 11. Observation Session
        // ====================================

        void writeSession(
            JSONWriter& json,
            const char* key,
            const Report& report,
            const std::optional<Session>& session,
            const std::vector<AstronomySatelliteStatistics>& statistics
        )
        {
            if (!session)
            {
                json.null(key);
                return;
            }

            json.object(key, [&]()
            {
                json.text(
                    "sessionId",
                    session->session.getId()
                );

                json.optionalIndex(
                    "candidateIndex",
                    session->candidateIndex
                );

                json.timestamp(
                    "startUtc",
                    session->session.getStartTime()
                );

                json.timestamp(
                    "endUtc",
                    session->session.getEndTime()
                );

                json.integer(
                    "exposureCount",
                    session->getExposureCount()
                );

                json.number(
                    "sessionDurationSeconds",
                    session->session.getDurationSeconds()
                );

                json.number(
                    "totalExposureSeconds",
                    session->getTotalExposureSeconds()
                );

                json.number(
                    "idleDurationSeconds",
                    session->session.getIdleDurationSeconds()
                );

                json.number(
                    "dutyCycle",
                    session->session.getDutyCycle()
                );

                json.optional(
                    "geometricOverlapSeconds",
                    session->getGeometricOverlapSeconds()
                );

                json.optional(
                    "geometricInterferencePercentage",
                    session->getGeometricInterferencePercentage()
                );

                json.optional(
                    "brightOverlapSeconds",
                    session->getBrightOverlapSeconds()
                );

                json.optional(
                    "brightInterferencePercentage",
                    session->getBrightInterferencePercentage()
                );

                json.optional(
                    "unknownOverlapSeconds",
                    session->getUnknownOverlapSeconds()
                );

                json.boolean(
                    "geometricAnalysisPerformed",
                    session->hasGeometricAnalysis()
                );

                json.boolean(
                    "brightnessAnalysisPerformed",
                    session->hasBrightnessAnalysis()
                );

                json.boolean(
                    "observationEligible",
                    session->isObservationEligible()
                );

                json.boolean(
                    "completeCoverage",
                    session->hasCompleteCoverage()
                );

                json.boolean(
                    "qualityWarnings",
                    session->hasQualityWarnings()
                );

                json.object("visibility", [&]()
                {
                    const auto& visibility =
                        session->visibility;

                    json.number(
                        "minimumTargetAltitudeDeg",
                        visibility.minimumTargetAltitudeDeg
                    );

                    json.number(
                        "maximumTargetAltitudeDeg",
                        visibility.maximumTargetAltitudeDeg
                    );

                    json.number(
                        "averageTargetAltitudeDeg",
                        visibility.averageTargetAltitudeDeg
                    );

                    json.number(
                        "maximumSolarAltitudeDeg",
                        visibility.maximumSolarAltitudeDeg
                    );

                    json.boolean(
                        "targetVisibilitySatisfied",
                        visibility.targetVisibilitySatisfied
                    );

                    json.boolean(
                        "darkSkySatisfied",
                        visibility.darkSkySatisfied
                    );

                    json.integer(
                        "evaluations",
                        visibility.evaluations
                    );

                    json.number(
                        "eligibleExposureRatio",
                        visibility.getEligibleExposureRatio()
                    );
                });

                if (report.config.includeSatelliteStatistics)
                {
                    writeSatelliteStatistics(json, statistics);
                }

                if (
                    report.config.includeExposureStatistics ||
                    report.config.includeInterferenceIntervals
                )
                {
                    writeExposures(json, report, *session);
                }
            });
        }

        // ====================================
        // 12. Optimization Candidate
        // ====================================

        void writeCandidate(
            JSONWriter& json,
            const ObservationScheduleCandidate& candidate,
            bool recommended
        )
        {
            json.object(nullptr, [&]()
            {
                json.integer(
                    "candidateIndex",
                    candidate.candidateIndex
                );

                if (candidate.rank > 0)
                {
                    json.integer("rank", candidate.rank);
                }
                else
                {
                    json.null("rank");
                }

                json.timestamp("startUtc", candidate.startTime);
                json.timestamp("endUtc", candidate.endTime);

                json.number(
                    "delaySeconds",
                    candidate.delaySeconds
                );

                json.number(
                    "averageTargetAltitudeDeg",
                    candidate.averageTargetAltitudeDeg
                );

                json.number(
                    "maximumSolarAltitudeDeg",
                    candidate.maximumSolarAltitudeDeg
                );

                if (candidate.geometricAnalysisPerformed)
                {
                    json.number(
                        "geometricOverlapSeconds",
                        candidate.geometricOverlapSeconds
                    );

                    json.number(
                        "geometricInterferenceRatio",
                        candidate.getGeometricInterferenceRatio()
                    );
                }
                else
                {
                    json.null("geometricOverlapSeconds");
                    json.null("geometricInterferenceRatio");
                }

                if (candidate.brightnessAnalysisPerformed)
                {
                    json.number(
                        "brightOverlapSeconds",
                        candidate.brightOverlapSeconds
                    );

                    json.number(
                        "unknownOverlapSeconds",
                        candidate.unknownOverlapSeconds
                    );

                    json.number(
                        "brightInterferenceRatio",
                        candidate.getBrightInterferenceRatio()
                    );
                }
                else
                {
                    json.null("brightOverlapSeconds");
                    json.null("unknownOverlapSeconds");
                    json.null("brightInterferenceRatio");
                }

                json.optional(
                    "brightestMagnitude",
                    candidate.brightestMagnitude
                );

                json.object("penalties", [&]()
                {
                    if (candidate.geometricAnalysisPerformed)
                    {
                        json.number(
                            "geometric",
                            candidate.geometricPenalty
                        );
                    }
                    else
                    {
                        json.null("geometric");
                    }

                    if (candidate.brightnessAnalysisPerformed)
                    {
                        json.number(
                            "brightness",
                            candidate.brightnessPenalty
                        );
                    }
                    else
                    {
                        json.null("brightness");
                    }

                    json.number("altitude", candidate.altitudePenalty);
                    json.number("delay", candidate.delayPenalty);
                    json.number("unknown", candidate.unknownPenalty);
                });

                json.number(
                    "objectiveCost",
                    candidate.objectiveCost
                );

                json.text(
                    "status",
                    ObservationScheduleScorer::
                        statusToString(candidate.status)
                );

                json.boolean(
                    "eligible",
                    candidate.isEligible()
                );

                json.boolean(
                    "baseline",
                    candidate.isBaseline()
                );

                json.boolean("recommended", recommended);

                json.boolean(
                    "geometricAnalysisPerformed",
                    candidate.geometricAnalysisPerformed
                );

                json.boolean(
                    "brightnessAnalysisPerformed",
                    candidate.brightnessAnalysisPerformed
                );

                json.boolean(
                    "completeCoverage",
                    candidate.hasCompleteCoverage()
                );

                json.boolean(
                    "qualityWarnings",
                    candidate.hasQualityWarnings()
                );

                json.integer(
                    "visibilityEvaluations",
                    candidate.visibilityEvaluations
                );

                json.integer(
                    "brightnessEvaluations",
                    candidate.brightnessEvaluations
                );

                json.number(
                    "evaluationMilliseconds",
                    candidate.evaluationMilliseconds
                );
            });
        }

        // ====================================
        // 13. Optimization Result
        // ====================================

        void writeOptimization(
            JSONWriter& json,
            const Report& report
        )
        {
            if (!report.optimization)
            {
                json.null("optimization");
                return;
            }

            const auto& result = *report.optimization;

            json.object("optimization", [&]()
            {
                json.boolean(
                    "solutionFound",
                    result.hasSolution()
                );

                json.boolean(
                    "improved",
                    result.hasImprovement()
                );

                json.boolean(
                    "baselineEligible",
                    result.hasEligibleBaseline()
                );

                json.optionalIndex(
                    "baselineCandidateIndex",
                    result.baselineCandidateIndex
                );

                json.optionalIndex(
                    "bestCandidateIndex",
                    result.bestCandidateIndex
                );

                json.integer(
                    "totalSearchPositions",
                    result.totalSearchPositions
                );

                json.integer(
                    "evaluatedCandidates",
                    result.getCandidateCount()
                );

                json.integer(
                    "eligibleCandidates",
                    result.getEligibleCandidateCount()
                );

                json.integer(
                    "rejectedCandidates",
                    result.getRejectedCandidateCount()
                );

                json.number(
                    "searchCompletionRatio",
                    result.getSearchCompletionRatio()
                );

                json.boolean(
                    "searchCompleted",
                    result.searchCompleted
                );

                json.boolean(
                    "exhaustiveSearchCompleted",
                    result.isExhaustiveSearchCompleted()
                );

                json.boolean(
                    "candidateLimitReached",
                    result.candidateLimitReached
                );

                json.boolean(
                    "stoppedEarly",
                    result.stoppedEarly
                );

                json.integer(
                    "crossingEvaluations",
                    result.totalCrossingEvaluations
                );

                json.integer(
                    "visibilityEvaluations",
                    result.totalVisibilityEvaluations
                );

                json.integer(
                    "brightnessEvaluations",
                    result.totalBrightnessEvaluations
                );

                if (report.config.includeOptimizationCandidates)
                {
                    const auto* best =
                        result.getBestCandidate();

                    json.array("candidates", [&]()
                    {
                        for (const auto& candidate :
                             result.candidates)
                        {
                            writeCandidate(
                                json,
                                candidate,
                                best &&
                                best->candidateIndex ==
                                    candidate.candidateIndex
                            );
                        }
                    });
                }
            });
        }

        // ====================================
        // 14. Optimization Comparison
        // ====================================

        void writeComparison(
            JSONWriter& json,
            const Report& report
        )
        {
            json.object("comparison", [&]()
            {
                json.boolean(
                    "improved",
                    report.hasImprovement()
                );

                json.optional(
                    "geometricReductionSeconds",
                    report.getGeometricReductionSeconds()
                );

                json.optional(
                    "geometricReductionPercentage",
                    report.getGeometricReductionPercentage()
                );

                json.optional(
                    "brightReductionSeconds",
                    report.getBrightReductionSeconds()
                );

                json.optional(
                    "objectiveImprovementPercentage",
                    report.getObjectiveImprovementPercentage()
                );

                json.optional(
                    "recommendedDelaySeconds",
                    report.getRecommendedDelaySeconds()
                );

                json.optional(
                    "objectiveCostReduction",
                    report.optimization
                        ? report.optimization->getObjectiveCostReduction()
                        : std::nullopt
                );

                json.optional(
                    "targetAltitudeImprovementDeg",
                    report.optimization
                        ? report.optimization->getTargetAltitudeImprovementDeg()
                        : std::nullopt
                );
            });
        }

        // ====================================
        // 15. Recommended Observation Schedule
        // ====================================

        void writeRecommendedSchedule(
            JSONWriter& json,
            const Report& report
        )
        {
            if (!report.recommended)
            {
                json.null("recommendedSchedule");
                return;
            }

            json.array("recommendedSchedule", [&]()
            {
                const auto& exposures =
                    report.recommended->session.getExposures();

                for (std::size_t i = 0;
                     i < exposures.size(); ++i)
                {
                    const auto& exposure = exposures[i];

                    json.object(nullptr, [&]()
                    {
                        json.integer("exposureIndex", i);

                        json.text(
                            "exposureId",
                            exposure.getId()
                        );

                        json.text(
                            "targetId",
                            exposure.getTargetId()
                        );

                        json.timestamp(
                            "startUtc",
                            exposure.getStartTime()
                        );

                        json.timestamp(
                            "endUtc",
                            exposure.getEndTime()
                        );

                        json.number(
                            "durationSeconds",
                            exposure.getDurationSeconds()
                        );
                    });
                }
            });
        }

        // ====================================
        // 16. Performance & Quality
        // ====================================

        void writePerformance(
            JSONWriter& json,
            const Report& report
        )
        {
            json.object("performance", [&]()
            {
                json.number(
                    "crossingAnalysisMilliseconds",
                    report.crossingAnalysisMilliseconds
                );

                json.number(
                    "optimizationMilliseconds",
                    report.optimizationMilliseconds
                );

                json.number(
                    "reportAnalysisMilliseconds",
                    report.reportAnalysisMilliseconds
                );

                json.number(
                    "executionMilliseconds",
                    report.executionMilliseconds
                );
            });

            json.object("quality", [&]()
            {
                json.boolean(
                    "warningsPresent",
                    report.hasQualityWarnings()
                );

                if (report.config.includeQualityWarnings)
                {
                    json.array("warnings", [&]()
                    {
                        for (const auto& warning :
                             report.qualityWarnings)
                        {
                            json.text(nullptr, warning);
                        }
                    });
                }
            });
        }
    }

    // ====================================
    // 17. JSON Report Writer
    // ====================================

    void AstronomyJSONReportExporter::write(
        const AstronomyInterferenceReport& report,
        std::ostream& output
    )
    {
        report.config.validate();

        JSONWriter json(
            output,
            report.config.prettyPrintJSON,
            report.config.numericPrecision
        );

        json.object(nullptr, [&]()
        {
            writeMetadata(json, report);

            writeRequest(json, report);

            writeConfiguration(json, report);

            writeCrossingAnalysis(json, report);

            writeSession(
                json,
                "baseline",
                report,
                report.baseline,
                report.baselineSatelliteStatistics
            );

            writeSession(
                json,
                "recommended",
                report,
                report.recommended,
                report.recommendedSatelliteStatistics
            );

            writeOptimization(json, report);

            writeComparison(json, report);

            if (report.config.includeRecommendedSchedule)
            {
                writeRecommendedSchedule(json, report);
            }

            writePerformance(json, report);
        });

        json.finish();
    }

    // ====================================
    // 18. JSON String
    // ====================================

    std::string AstronomyJSONReportExporter::toJSON(
        const AstronomyInterferenceReport& report
    )
    {
        std::ostringstream output;

        write(report, output);

        return output.str();
    }

    // ====================================
    // 19. JSON File Export
    // ====================================

    void AstronomyJSONReportExporter::exportToFile(
        const AstronomyInterferenceReport& report,
        const std::filesystem::path& path
    )
    {
        report.config.validate();

        if (path.empty() || path.filename().empty())
        {
            throw std::invalid_argument(
                "JSON output path must not be empty."
            );
        }

        const auto parent = path.parent_path();

        if (!parent.empty())
        {
            std::filesystem::create_directories(parent);
        }

        std::ofstream output(
            path,
            std::ios::out |
            std::ios::binary |
            std::ios::trunc
        );

        if (!output.is_open())
        {
            throw std::runtime_error(
                "Failed to open JSON file: " +
                path.string()
            );
        }

        write(report, output);

        output.close();

        if (!output)
        {
            throw std::runtime_error(
                "Failed to write JSON file: " +
                path.string()
            );
        }
    }
}