#pragma once

#include <ostream>
#include <filesystem>

#include "astronomy/AstronomyInterferenceReport.hpp"

namespace orbit
{
    class AstronomyCSVReportExporter
    {
    public:
        static void writeSummary(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeSatelliteStatistics(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeExposureStatistics(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeCrossingEvents(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeInterferenceIntervals(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeOptimizationCandidates(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeRecommendedSchedule(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void writeQualityWarnings(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        static void exportToDirectory(
            const AstronomyInterferenceReport& report,
            const std::filesystem::path& directory
        );
    };
}