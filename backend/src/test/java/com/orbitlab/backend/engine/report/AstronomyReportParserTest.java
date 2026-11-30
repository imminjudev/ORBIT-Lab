package com.orbitlab.backend.engine.report;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.ObservationStationResponse;
import com.orbitlab.backend.engine.AstronomyEngineService;
import com.orbitlab.backend.engine.EngineExecutionResult;
import com.orbitlab.backend.exception.ReportParsingException;
import com.orbitlab.backend.model.entity.AnalysisJob;
import com.orbitlab.backend.model.entity.AnalysisResult;
import com.orbitlab.backend.model.enums.AnalysisStatus;
import com.orbitlab.backend.model.enums.AnalysisType;
import com.orbitlab.backend.model.enums.OrbitFormat;

import org.junit.jupiter.api.BeforeAll;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.TestInstance;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;

import tools.jackson.core.type.TypeReference;
import tools.jackson.databind.json.JsonMapper;

import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Instant;
import java.util.List;
import java.util.Map;
import java.util.Set;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest
@TestInstance(TestInstance.Lifecycle.PER_CLASS)
class AstronomyReportParserTest {

    @Autowired
    private AstronomyEngineService engineService;

    @Autowired
    private AstronomyReportParser parser;

    @Autowired
    private AstronomyResultMapper resultMapper;

    @Autowired
    private JsonMapper jsonMapper;

    private EngineExecutionResult execution;

    private String sampleJson;

    private static final Instant START_TIME =
            Instant.parse("2026-11-26T10:49:05Z");

    private static final Instant END_TIME =
            Instant.parse("2026-11-26T10:50:05Z");

    private static final String TARGET_ID = "M31";

    private static final Set<Long> SATELLITE_IDS =
            Set.of(25544L);

    // ============================================
    // Generate Real C++ Report
    // ============================================

    @BeforeAll
    void generateReport() throws Exception {

        AstronomyAnalysisRequest request =
                new AstronomyAnalysisRequest(
                        List.of(1L),
                        TARGET_ID,
                        1L,
                        START_TIME,
                        END_TIME,
                        20.0,
                        0.0,
                        1,
                        "circular",
                        3600.0,
                        null,
                        null,
                        0.0,
                        100.0,
                        0.3,
                        "balanced",
                        "exhaustive",
                        5.0,
                        5.0,
                        1.0,
                        1.0,
                        true,
                        8.0,
                        10000
                );

        ObservationStationResponse station =
                new ObservationStationResponse(
                        1L,
                        "TEST STATION",
                        36.8151,
                        127.1139,
                        0.0,
                        START_TIME
                );

        execution = engineService.execute(
                request,
                OrbitFormat.OMM,
                Path.of("data/samples/iss.csv"),
                List.of(0),
                Path.of(
                        "data/samples/astronomical_targets.csv"
                ),
                station
        );

        sampleJson = Files.readString(
                execution.reportFile()
        );
    }

    // ============================================
    // Helper Methods
    // ============================================

    private ParsedAstronomyReport parseSample() {

        return parser.parse(
                execution,
                TARGET_ID,
                SATELLITE_IDS
        );
    }

    private ParsedAstronomyReport parse(
            Map<String, Object> report
    ) {

        return parser.parseJson(
                jsonMapper.writeValueAsString(report),
                TARGET_ID,
                SATELLITE_IDS
        );
    }

    private Map<String, Object> copySample() {

        return jsonMapper.readValue(
                sampleJson,
                new TypeReference<Map<String, Object>>() {}
        );
    }

    @SuppressWarnings("unchecked")
    private Map<String, Object> section(
            Map<String, Object> report,
            String key
    ) {

        return (Map<String, Object>) report.get(key);
    }

    private AnalysisJob createRunningJob() {

        AnalysisJob job = new AnalysisJob(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                """
                {
                    "targetId": "M31"
                }
                """
        );

        job.markRunning();

        return job;
    }

    // ============================================
    // 1. Real Report Parsing
    // ============================================

    @Test
    void testParseRealEngineReport() {

        ParsedAstronomyReport report =
                parseSample();

        assertEquals(
                "1.0.0",
                report.schemaVersion()
        );

        assertNotNull(report.generatedAtUtc());

        assertEquals(
                TARGET_ID,
                report.targetId()
        );

        assertEquals(
                "Andromeda Galaxy",
                report.targetName()
        );

        assertEquals(
                SATELLITE_IDS,
                report.expectedSatelliteIds()
        );

        assertTrue(report.hasSolution());

        assertNotNull(report.baseline());

        assertNotNull(report.recommended());

        assertEquals(
                14.25,
                report.baseline()
                        .geometricOverlapSeconds(),
                0.000001
        );

        assertEquals(
                0.0,
                report.recommended()
                        .geometricOverlapSeconds(),
                0.000001
        );

        assertEquals(
                100.0,
                report.comparison()
                        .geometricReductionPercentage(),
                0.000001
        );

        assertEquals(
                15.0,
                report.comparison()
                        .recommendedDelaySeconds(),
                0.000001
        );

        assertEquals(
                9L,
                report.optimization()
                        .evaluatedCandidates()
        );

        assertTrue(
                report.optimization()
                        .exhaustiveSearchCompleted()
        );

        assertEquals(
                1,
                report.recommendedSchedule().size()
        );

        assertEquals(
                START_TIME.plusSeconds(15),
                report.recommendedSchedule()
                        .get(0)
                        .startUtc()
        );

        assertEquals(
                START_TIME.plusSeconds(35),
                report.recommendedSchedule()
                        .get(0)
                        .endUtc()
        );

        assertTrue(
                report.performance()
                        .executionMilliseconds() >= 0
        );

        assertTrue(report.hasWarnings());

        assertEquals(
                sampleJson,
                report.rawJson()
        );

        System.out.println(
                "[REPORT] Schema: "
                        + report.schemaVersion()
        );

        System.out.println(
                "[REPORT] Target: "
                        + report.targetName()
        );

        System.out.println(
                "[REPORT] Solution found: "
                        + report.hasSolution()
        );

        System.out.println(
                "[REPORT] Geometric reduction: "
                        + report.comparison()
                                .geometricReductionPercentage()
                        + "%"
        );

        System.out.println(
                "[REPORT] Engine time: "
                        + report.performance()
                                .executionMilliseconds()
                        + " ms"
        );

        System.out.println(
                "[REPORT] Quality warnings: "
                        + report.qualityWarnings().size()
        );
    }

    // ============================================
    // 2. Schema Version Validation
    // ============================================

    @Test
    void testUnsupportedSchemaVersion() {

        Map<String, Object> report = copySample();

        report.put(
                "schemaVersion",
                "99.0.0"
        );

        assertThrows(
                ReportParsingException.class,
                () -> parse(report)
        );
    }

    // ============================================
    // 3. Invalid JSON
    // ============================================

    @Test
    void testMalformedJson() {

        assertThrows(
                ReportParsingException.class,
                () -> parser.parseJson(
                        "{ invalid json }",
                        TARGET_ID,
                        SATELLITE_IDS
                )
        );

        assertThrows(
                ReportParsingException.class,
                () -> parser.parseJson(
                        sampleJson + "{}",
                        TARGET_ID,
                        SATELLITE_IDS
                )
        );
    }

    // ============================================
    // 4. Missing Required Field
    // ============================================

    @Test
    void testMissingPerformanceSection() {

        Map<String, Object> report = copySample();

        report.remove("performance");

        assertThrows(
                ReportParsingException.class,
                () -> parse(report)
        );
    }

    // ============================================
    // 5. Target Validation
    // ============================================

    @Test
    void testReportTargetMismatch() {

        assertThrows(
                ReportParsingException.class,
                () -> parser.parseJson(
                        sampleJson,
                        "M42",
                        SATELLITE_IDS
                )
        );
    }

    // ============================================
    // 6. Satellite Validation
    // ============================================

    @Test
    void testReportSatelliteMismatch() {

        assertThrows(
                ReportParsingException.class,
                () -> parser.parseJson(
                        sampleJson,
                        TARGET_ID,
                        Set.of(999999L)
                )
        );
    }

    // ============================================
    // 7. Performance Validation
    // ============================================

    @Test
    void testInvalidExecutionTime() {

        Map<String, Object> report = copySample();

        section(report, "performance")
                .put(
                        "executionMilliseconds",
                        -1.0
                );

        assertThrows(
                ReportParsingException.class,
                () -> parse(report)
        );
    }

    // ============================================
    // 8. Optimization Count Validation
    // ============================================

    @Test
    void testInvalidCandidateCounts() {

        Map<String, Object> report = copySample();

        section(report, "optimization")
                .put(
                        "eligibleCandidates",
                        Long.MAX_VALUE
                );

        assertThrows(
                ReportParsingException.class,
                () -> parse(report)
        );
    }

    // ============================================
    // 9. No Eligible Solution
    // ============================================

    @Test
    void testReportWithoutSolution() {

        Map<String, Object> report = copySample();

        Map<String, Object> optimization =
                section(report, "optimization");

        optimization.put("solutionFound", false);

        optimization.put("improved", false);

        optimization.put("baselineEligible", false);

        optimization.put("eligibleCandidates", 0);

        optimization.put(
                "rejectedCandidates",
                optimization.get(
                        "evaluatedCandidates"
                )
        );

        section(report, "baseline")
                .put(
                        "observationEligible",
                        false
                );

        Map<String, Object> comparison =
                section(report, "comparison");

        comparison.put("improved", false);

        comparison.put(
                "geometricReductionSeconds",
                null
        );

        comparison.put(
                "geometricReductionPercentage",
                null
        );

        comparison.put(
                "objectiveImprovementPercentage",
                null
        );

        comparison.put(
                "recommendedDelaySeconds",
                null
        );

        report.put("recommended", null);

        report.put("recommendedSchedule", null);

        ParsedAstronomyReport parsed =
                parse(report);

        assertFalse(parsed.hasSolution());

        assertNull(parsed.recommended());

        assertTrue(
                parsed.recommendedSchedule().isEmpty()
        );

        assertNull(
                parsed.comparison()
                        .geometricReductionPercentage()
        );

        AnalysisResult result =
                resultMapper.toEntity(
                        createRunningJob(),
                        parsed
                );

        assertNotNull(result.getResultJson());
    }

    // ============================================
    // 10. Nullable Metrics
    // ============================================

    @Test
    void testNullBrightnessMetrics() {

        Map<String, Object> report = copySample();

        Map<String, Object> baseline =
                section(report, "baseline");

        baseline.put(
                "brightOverlapSeconds",
                null
        );

        baseline.put(
                "brightInterferencePercentage",
                null
        );

        baseline.put(
                "unknownOverlapSeconds",
                null
        );

        ParsedAstronomyReport parsed =
                parse(report);

        assertNull(
                parsed.baseline()
                        .brightOverlapSeconds()
        );

        assertNull(
                parsed.baseline()
                        .brightInterferencePercentage()
        );

        assertNull(
                parsed.baseline()
                        .unknownOverlapSeconds()
        );
    }

    // ============================================
    // 11. Schedule Consistency
    // ============================================

    @Test
    void testInvalidRecommendedSchedule() {

        Map<String, Object> report = copySample();

        report.put(
                "recommendedSchedule",
                List.of()
        );

        assertThrows(
                ReportParsingException.class,
                () -> parse(report)
        );
    }

    // ============================================
    // 12. Analysis Result Mapping
    // ============================================

    @Test
    void testMapReportToAnalysisResult() {

        ParsedAstronomyReport report =
                parseSample();

        AnalysisJob job = createRunningJob();

        AnalysisResult result =
                resultMapper.toEntity(
                        job,
                        report
                );

        assertEquals(
                job.getId(),
                result.getJob().getId()
        );

        assertEquals(
                report.schemaVersion(),
                result.getSchemaVersion()
        );

        assertEquals(
                report.rawJson(),
                result.getResultJson()
        );

        assertEquals(
                report.performance()
                        .executionMilliseconds(),
                result.getExecutionTimeMs(),
                0.000001
        );

        assertEquals(
                AnalysisStatus.RUNNING,
                job.getStatus()
        );

        assertNotNull(result.getCreatedAt());
    }

    // ============================================
    // 13. Invalid Job Status
    // ============================================

    @Test
    void testRejectPendingJobMapping() {

        AnalysisJob job = new AnalysisJob(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                "{}"
        );

        ParsedAstronomyReport report =
                parseSample();

        assertThrows(
                IllegalStateException.class,
                () -> resultMapper.toEntity(
                        job,
                        report
                )
        );
    }
}