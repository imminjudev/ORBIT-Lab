package com.orbitlab.backend.engine.report;

import com.orbitlab.backend.engine.EngineExecutionResult;
import com.orbitlab.backend.exception.ReportParsingException;

import org.springframework.stereotype.Component;

import tools.jackson.core.type.TypeReference;
import tools.jackson.databind.DeserializationFeature;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.time.Instant;
import java.time.format.DateTimeParseException;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

@Component
public class AstronomyReportParser {

    private static final String SUPPORTED_SCHEMA = "1.0.0";

    private static final int MAX_REPORT_BYTES =
            16 * 1024 * 1024;

    private final JsonMapper jsonMapper;

    public AstronomyReportParser(JsonMapper jsonMapper) {
        this.jsonMapper = jsonMapper;
    }

    // ============================================
    // Read Engine Report
    // ============================================

    public ParsedAstronomyReport parse(
            EngineExecutionResult execution,
            String expectedTargetId,
            Set<Long> expectedSatelliteIds
    ) {

        if (execution == null) {

            throw new ReportParsingException(
                    "Engine execution result is required."
            );
        }

        if (execution.exitCode() != 0) {

            throw new ReportParsingException(
                    "Cannot parse a failed engine execution."
            );
        }

        if (execution.reportFile() == null
                || !Files.isRegularFile(
                        execution.reportFile()
                )) {

            throw new ReportParsingException(
                    "Engine report file not found."
            );
        }

        try (var input = Files.newInputStream(
                execution.reportFile()
        )) {

            byte[] bytes = input.readNBytes(
                    MAX_REPORT_BYTES + 1
            );

            if (bytes.length > MAX_REPORT_BYTES) {

                throw new ReportParsingException(
                        "Engine report exceeds the size limit."
                );
            }

            String json = StandardCharsets.UTF_8
                    .newDecoder()
                    .decode(ByteBuffer.wrap(bytes))
                    .toString();

            return parseJson(
                    json,
                    expectedTargetId,
                    expectedSatelliteIds
            );

        } catch (IOException exception) {

            throw new ReportParsingException(
                    "Failed to read engine report.",
                    exception
            );
        }
    }

    // ============================================
    // Parse JSON
    // ============================================

    public ParsedAstronomyReport parseJson(
            String json,
            String expectedTargetId,
            Set<Long> expectedSatelliteIds
    ) {

        if (json == null || json.isBlank()) {

            throw new ReportParsingException(
                    "Engine report is empty."
            );
        }

        if (json.getBytes(StandardCharsets.UTF_8).length
                > MAX_REPORT_BYTES) {

            throw new ReportParsingException(
                    "Engine report exceeds the size limit."
            );
        }

        if (expectedTargetId == null
                || expectedTargetId.isBlank()
                || expectedSatelliteIds == null
                || expectedSatelliteIds.isEmpty()) {

            throw new ReportParsingException(
                    "Expected target and satellites are required."
            );
        }

        Map<String, Object> root;

        try {

            root = jsonMapper
                    .readerFor(
                            new TypeReference<
                                    Map<String, Object>
                            >() {}
                    )
                    .with(
                            DeserializationFeature
                                    .FAIL_ON_TRAILING_TOKENS
                    )
                    .readValue(json);

        } catch (RuntimeException exception) {

            throw new ReportParsingException(
                    "Invalid engine report JSON.",
                    exception
            );
        }

        if (root == null) {

            throw new ReportParsingException(
                    "Engine report must be a JSON object."
            );
        }

        // Schema version

        String schemaVersion =
                text(root, "schemaVersion");

        if (!SUPPORTED_SCHEMA.equals(schemaVersion)) {

            throw new ReportParsingException(
                    "Unsupported report schema: "
                            + schemaVersion
            );
        }

        // Metadata

        String reportId = text(root, "reportId");

        String reportName = text(root, "reportName");

        Instant generatedAtUtc =
                timestamp(root, "generatedAtUtc");

        // Target

        Map<?, ?> target = object(root, "target");

        String targetId = text(target, "id");

        String targetName = text(target, "name");

        if (!expectedTargetId.equals(targetId)) {

            throw new ReportParsingException(
                    "Report target does not match request."
            );
        }

        // Satellites

        Set<Long> satelliteIds =
                parseSatelliteIds(root);

        if (!satelliteIds.equals(expectedSatelliteIds)) {

            throw new ReportParsingException(
                    "Report satellites do not match request."
            );
        }

        // Observation sessions

        var baseline = parseObservation(
                optionalObject(root, "baseline")
        );

        var recommended = parseObservation(
                optionalObject(root, "recommended")
        );

        // Optimization

        var optimization = parseOptimization(
                object(root, "optimization")
        );

        // Comparison

        var comparison = parseComparison(
                object(root, "comparison")
        );

        // Performance

        var performance = parsePerformance(
                object(root, "performance")
        );

        // Recommended schedule

        List<ParsedAstronomyReport.ScheduleEntry> schedule =
                parseSchedule(root, targetId);

        // Quality warnings

        List<String> warnings =
                parseQualityWarnings(root);

        // Cross-field validation

        validateConsistency(
                recommended,
                optimization,
                schedule
        );

        return new ParsedAstronomyReport(
                schemaVersion,
                reportId,
                reportName,
                generatedAtUtc,
                targetId,
                targetName,
                satelliteIds,
                baseline,
                recommended,
                optimization,
                comparison,
                performance,
                schedule,
                warnings,
                json
        );
    }

    // ============================================
    // Satellite IDs
    // ============================================

    private Set<Long> parseSatelliteIds(
            Map<?, ?> root
    ) {

        List<?> values = array(
                root,
                "expectedSatelliteIds"
        );

        Set<Long> satelliteIds = new HashSet<>();

        for (Object value : values) {

            long id = integerValue(
                    value,
                    "expectedSatelliteIds"
            );

            if (id <= 0 || !satelliteIds.add(id)) {

                throw new ReportParsingException(
                        "Invalid or duplicate satellite ID."
                );
            }
        }

        if (satelliteIds.isEmpty()) {

            throw new ReportParsingException(
                    "Report contains no satellite IDs."
            );
        }

        return satelliteIds;
    }

    // ============================================
    // Observation Session
    // ============================================

    private ParsedAstronomyReport.ObservationSummary
    parseObservation(Map<?, ?> node) {

        if (node == null) {
            return null;
        }

        Instant start = timestamp(node, "startUtc");

        Instant end = timestamp(node, "endUtc");

        validateTimeRange(start, end);

        int exposureCount = integer(
                node,
                "exposureCount"
        );

        if (exposureCount < 1) {

            throw new ReportParsingException(
                    "Invalid exposure count."
            );
        }

        double totalExposure = nonNegativeNumber(
                node,
                "totalExposureSeconds"
        );

        if (totalExposure <= 0) {

            throw new ReportParsingException(
                    "Total exposure must be positive."
            );
        }

        return new ParsedAstronomyReport
                .ObservationSummary(
                        start,
                        end,
                        exposureCount,
                        totalExposure,
                        optionalNonNegativeNumber(
                                node,
                                "geometricOverlapSeconds"
                        ),
                        optionalPercentage(
                                node,
                                "geometricInterferencePercentage"
                        ),
                        optionalNonNegativeNumber(
                                node,
                                "brightOverlapSeconds"
                        ),
                        optionalPercentage(
                                node,
                                "brightInterferencePercentage"
                        ),
                        optionalNonNegativeNumber(
                                node,
                                "unknownOverlapSeconds"
                        ),
                        bool(node, "observationEligible"),
                        bool(node, "completeCoverage")
                );
    }

    // ============================================
    // Optimization
    // ============================================

    private ParsedAstronomyReport.OptimizationSummary
    parseOptimization(Map<?, ?> node) {

        long total = nonNegativeInteger(
                node,
                "totalSearchPositions"
        );

        long evaluated = nonNegativeInteger(
                node,
                "evaluatedCandidates"
        );

        long eligible = nonNegativeInteger(
                node,
                "eligibleCandidates"
        );

        long rejected = nonNegativeInteger(
                node,
                "rejectedCandidates"
        );

        if (evaluated > total
                || eligible > evaluated
                || rejected != evaluated - eligible) {

            throw new ReportParsingException(
                    "Inconsistent optimization candidate counts."
            );
        }

        boolean solutionFound =
                bool(node, "solutionFound");

        if (solutionFound != (eligible > 0)) {

            throw new ReportParsingException(
                    "Inconsistent optimization solution status."
            );
        }

        return new ParsedAstronomyReport
                .OptimizationSummary(
                        solutionFound,
                        bool(node, "improved"),
                        bool(node, "baselineEligible"),
                        total,
                        evaluated,
                        eligible,
                        rejected,
                        bool(node, "searchCompleted"),
                        bool(node, "exhaustiveSearchCompleted"),
                        bool(node, "candidateLimitReached"),
                        bool(node, "stoppedEarly")
                );
    }

    // ============================================
    // Comparison
    // ============================================

    private ParsedAstronomyReport.ComparisonSummary
    parseComparison(Map<?, ?> node) {

        return new ParsedAstronomyReport
                .ComparisonSummary(
                        bool(node, "improved"),
                        optionalNumber(
                                node,
                                "geometricReductionSeconds"
                        ),
                        optionalNumber(
                                node,
                                "geometricReductionPercentage"
                        ),
                        optionalNumber(
                                node,
                                "brightReductionSeconds"
                        ),
                        optionalNumber(
                                node,
                                "objectiveImprovementPercentage"
                        ),
                        optionalNonNegativeNumber(
                                node,
                                "recommendedDelaySeconds"
                        ),
                        optionalNumber(
                                node,
                                "objectiveCostReduction"
                        ),
                        optionalNumber(
                                node,
                                "targetAltitudeImprovementDeg"
                        )
                );
    }

    // ============================================
    // Performance
    // ============================================

    private ParsedAstronomyReport.PerformanceSummary
    parsePerformance(Map<?, ?> node) {

        return new ParsedAstronomyReport
                .PerformanceSummary(
                        nonNegativeNumber(
                                node,
                                "crossingAnalysisMilliseconds"
                        ),
                        nonNegativeNumber(
                                node,
                                "optimizationMilliseconds"
                        ),
                        nonNegativeNumber(
                                node,
                                "reportAnalysisMilliseconds"
                        ),
                        nonNegativeNumber(
                                node,
                                "executionMilliseconds"
                        )
                );
    }

    // ============================================
    // Recommended Schedule
    // ============================================

    private List<ParsedAstronomyReport.ScheduleEntry>
    parseSchedule(
            Map<?, ?> root,
            String expectedTargetId
    ) {

        if (root.get("recommendedSchedule") == null) {
            return List.of();
        }

        List<?> values = array(
                root,
                "recommendedSchedule"
        );

        List<ParsedAstronomyReport.ScheduleEntry> entries =
                new ArrayList<>();

        Instant previousEnd = null;

        Set<String> exposureIds = new HashSet<>();

        for (Object value : values) {

            if (!(value instanceof Map<?, ?> item)) {

                throw new ReportParsingException(
                        "Invalid schedule entry."
                );
            }

            int index = integer(
                    item,
                    "exposureIndex"
            );

            if (index != entries.size()) {

                throw new ReportParsingException(
                        "Invalid schedule exposure index."
                );
            }

            String exposureId = text(
                    item,
                    "exposureId"
            );

            if (!exposureIds.add(exposureId)) {

                throw new ReportParsingException(
                        "Duplicate exposure ID."
                );
            }

            String targetId = text(item, "targetId");

            if (!expectedTargetId.equals(targetId)) {

                throw new ReportParsingException(
                        "Schedule target mismatch."
                );
            }

            Instant start = timestamp(item, "startUtc");

            Instant end = timestamp(item, "endUtc");

            validateTimeRange(start, end);

            if (previousEnd != null
                    && start.isBefore(previousEnd)) {

                throw new ReportParsingException(
                        "Recommended exposures overlap."
                );
            }

            double duration = nonNegativeNumber(
                    item,
                    "durationSeconds"
            );

            if (duration <= 0) {

                throw new ReportParsingException(
                        "Invalid exposure duration."
                );
            }

            entries.add(
                    new ParsedAstronomyReport.ScheduleEntry(
                            index,
                            exposureId,
                            targetId,
                            start,
                            end,
                            duration
                    )
            );

            previousEnd = end;
        }

        return List.copyOf(entries);
    }

    // ============================================
    // Quality Warnings
    // ============================================

    private List<String> parseQualityWarnings(
            Map<?, ?> root
    ) {

        Map<?, ?> quality = object(root, "quality");

        List<?> values = array(quality, "warnings");

        List<String> warnings = new ArrayList<>();

        for (Object value : values) {

            if (!(value instanceof String warning)
                    || warning.isBlank()) {

                throw new ReportParsingException(
                        "Invalid report quality warning."
                );
            }

            warnings.add(warning);
        }

        boolean warningsPresent = bool(
                quality,
                "warningsPresent"
        );

        if (warningsPresent != !warnings.isEmpty()) {

            throw new ReportParsingException(
                    "Inconsistent quality warning status."
            );
        }

        return List.copyOf(warnings);
    }

    // ============================================
    // Cross-field Validation
    // ============================================

    private void validateConsistency(
            ParsedAstronomyReport.ObservationSummary recommended,
            ParsedAstronomyReport.OptimizationSummary optimization,
            List<ParsedAstronomyReport.ScheduleEntry> schedule
    ) {

        if (optimization.solutionFound()) {

            if (recommended == null
                    || !recommended.observationEligible()
                    || schedule.isEmpty()) {

                throw new ReportParsingException(
                        "Solution found without valid recommendation."
                );
            }

            if (schedule.size()
                    != recommended.exposureCount()) {

                throw new ReportParsingException(
                        "Recommended exposure count mismatch."
                );
            }

            for (var entry : schedule) {

                if (entry.startUtc().isBefore(
                            recommended.startUtc()
                    )
                        || entry.endUtc().isAfter(
                                recommended.endUtc()
                        )) {

                    throw new ReportParsingException(
                            "Exposure outside recommended session."
                    );
                }
            }

        } else {

            if (recommended != null || !schedule.isEmpty()) {

                throw new ReportParsingException(
                        "Unexpected recommendation without solution."
                );
            }
        }
    }

    private void validateTimeRange(
            Instant start,
            Instant end
    ) {

        if (!end.isAfter(start)) {

            throw new ReportParsingException(
                    "Invalid report time range."
            );
        }
    }

    // ============================================
    // Strict JSON Type Helpers
    // ============================================

    private Map<?, ?> object(
            Map<?, ?> parent,
            String key
    ) {

        if (!(parent.get(key)
                instanceof Map<?, ?> value)) {

            throw invalidField(key);
        }

        return value;
    }

    private Map<?, ?> optionalObject(
            Map<?, ?> parent,
            String key
    ) {

        if (parent.get(key) == null) {
            return null;
        }

        return object(parent, key);
    }

    private List<?> array(
            Map<?, ?> parent,
            String key
    ) {

        if (!(parent.get(key)
                instanceof List<?> value)) {

            throw invalidField(key);
        }

        return value;
    }

    private String text(
            Map<?, ?> parent,
            String key
    ) {

        if (!(parent.get(key) instanceof String value)
                || value.isBlank()) {

            throw invalidField(key);
        }

        return value;
    }

    private boolean bool(
            Map<?, ?> parent,
            String key
    ) {

        if (!(parent.get(key) instanceof Boolean value)) {

            throw invalidField(key);
        }

        return value;
    }

    private Instant timestamp(
            Map<?, ?> parent,
            String key
    ) {

        try {

            return Instant.parse(text(parent, key));

        } catch (DateTimeParseException exception) {

            throw new ReportParsingException(
                    "Invalid timestamp: " + key,
                    exception
            );
        }
    }

    private long integerValue(
            Object value,
            String key
    ) {

        if (value instanceof Byte
                || value instanceof Short
                || value instanceof Integer
                || value instanceof Long) {

            return ((Number) value).longValue();
        }

        if (value instanceof BigInteger bigInteger) {

            try {

                return bigInteger.longValueExact();

            } catch (ArithmeticException exception) {

                throw invalidField(key);
            }
        }

        throw invalidField(key);
    }

    private long nonNegativeInteger(
            Map<?, ?> parent,
            String key
    ) {

        long value = integerValue(
                parent.get(key),
                key
        );

        if (value < 0) {

            throw invalidField(key);
        }

        return value;
    }

    private int integer(
            Map<?, ?> parent,
            String key
    ) {

        long value = nonNegativeInteger(
                parent,
                key
        );

        if (value > Integer.MAX_VALUE) {

            throw invalidField(key);
        }

        return (int) value;
    }

    private double number(
            Map<?, ?> parent,
            String key
    ) {

        if (!(parent.get(key) instanceof Number value)) {

            throw invalidField(key);
        }

        double result = value.doubleValue();

        if (!Double.isFinite(result)) {

            throw invalidField(key);
        }

        return result;
    }

    private double nonNegativeNumber(
            Map<?, ?> parent,
            String key
    ) {

        double value = number(parent, key);

        if (value < 0) {

            throw invalidField(key);
        }

        return value;
    }

    private Double optionalNumber(
            Map<?, ?> parent,
            String key
    ) {

        if (parent.get(key) == null) {
            return null;
        }

        return number(parent, key);
    }

    private Double optionalNonNegativeNumber(
            Map<?, ?> parent,
            String key
    ) {

        if (parent.get(key) == null) {
            return null;
        }

        return nonNegativeNumber(parent, key);
    }

    private Double optionalPercentage(
            Map<?, ?> parent,
            String key
    ) {

        Double value = optionalNumber(parent, key);

        if (value != null
                && (value < 0 || value > 100)) {

            throw invalidField(key);
        }

        return value;
    }

    private ReportParsingException invalidField(
            String key
    ) {

        return new ReportParsingException(
                "Missing or invalid report field: " + key
        );
    }
}