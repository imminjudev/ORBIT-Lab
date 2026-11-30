package com.orbitlab.backend.engine.report;

import java.time.Instant;
import java.util.List;
import java.util.Set;

public record ParsedAstronomyReport(

        String schemaVersion,

        String reportId,

        String reportName,

        Instant generatedAtUtc,

        String targetId,

        String targetName,

        Set<Long> expectedSatelliteIds,

        ObservationSummary baseline,

        ObservationSummary recommended,

        OptimizationSummary optimization,

        ComparisonSummary comparison,

        PerformanceSummary performance,

        List<ScheduleEntry> recommendedSchedule,

        List<String> qualityWarnings,

        String rawJson

) {

    public ParsedAstronomyReport {

        expectedSatelliteIds =
                Set.copyOf(expectedSatelliteIds);

        recommendedSchedule =
                List.copyOf(recommendedSchedule);

        qualityWarnings =
                List.copyOf(qualityWarnings);
    }

    // ============================================
    // Observation Summary
    // ============================================

    public record ObservationSummary(

            Instant startUtc,

            Instant endUtc,

            int exposureCount,

            double totalExposureSeconds,

            Double geometricOverlapSeconds,

            Double geometricInterferencePercentage,

            Double brightOverlapSeconds,

            Double brightInterferencePercentage,

            Double unknownOverlapSeconds,

            boolean observationEligible,

            boolean completeCoverage

    ) {
    }

    // ============================================
    // Optimization Summary
    // ============================================

    public record OptimizationSummary(

            boolean solutionFound,

            boolean improved,

            boolean baselineEligible,

            long totalSearchPositions,

            long evaluatedCandidates,

            long eligibleCandidates,

            long rejectedCandidates,

            boolean searchCompleted,

            boolean exhaustiveSearchCompleted,

            boolean candidateLimitReached,

            boolean stoppedEarly

    ) {
    }

    // ============================================
    // Comparison Summary
    // ============================================

    public record ComparisonSummary(

            boolean improved,

            Double geometricReductionSeconds,

            Double geometricReductionPercentage,

            Double brightReductionSeconds,

            Double objectiveImprovementPercentage,

            Double recommendedDelaySeconds,

            Double objectiveCostReduction,

            Double targetAltitudeImprovementDeg

    ) {
    }

    // ============================================
    // Performance Summary
    // ============================================

    public record PerformanceSummary(

            double crossingAnalysisMilliseconds,

            double optimizationMilliseconds,

            double reportAnalysisMilliseconds,

            double executionMilliseconds

    ) {
    }

    // ============================================
    // Recommended Schedule
    // ============================================

    public record ScheduleEntry(

            int exposureIndex,

            String exposureId,

            String targetId,

            Instant startUtc,

            Instant endUtc,

            double durationSeconds

    ) {
    }

    public boolean hasSolution() {

        return optimization != null
                && optimization.solutionFound();
    }

    public boolean hasWarnings() {

        return !qualityWarnings.isEmpty();
    }
}