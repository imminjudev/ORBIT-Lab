package com.orbitlab.backend;

import com.orbitlab.backend.dto.request.*;
import com.orbitlab.backend.model.enums.OrbitFormat;
import com.orbitlab.backend.repository.*;
import com.orbitlab.backend.service.job.AnalysisJobWorker;

import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.Test;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.boot.test.web.server.LocalServerPort;

import tools.jackson.core.type.TypeReference;
import tools.jackson.databind.json.JsonMapper;

import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.time.Duration;
import java.time.Instant;
import java.util.List;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.ThreadLocalRandom;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest(
        webEnvironment =
                SpringBootTest.WebEnvironment.RANDOM_PORT,
        properties = "orbitlab.jobs.enabled=false"
)
class BackendIntegrationTest {

    @LocalServerPort
    private int port;

    @Autowired
    private JsonMapper jsonMapper;

    @Autowired
    private AnalysisJobWorker worker;

    @Autowired
    private SatelliteRepository satelliteRepository;

    @Autowired
    private OrbitalElementRepository orbitalRepository;

    @Autowired
    private AstronomicalTargetRepository targetRepository;

    @Autowired
    private ObservationStationRepository stationRepository;

    @Autowired
    private AnalysisJobRepository jobRepository;

    @Autowired
    private AnalysisResultRepository resultRepository;

    private final HttpClient client = HttpClient.newBuilder()
            .connectTimeout(Duration.ofSeconds(5))
            .build();

    private Long noradId;
    private Long orbitalId;
    private String targetId;
    private Long stationId;
    private String jobId;

    private static final Instant START_TIME =
            Instant.parse("2026-11-26T10:49:05Z");

    private static final Instant EPOCH =
            Instant.parse("2026-11-25T21:53:31.475904Z");

    // ============================================
    // HTTP Client Helpers
    // ============================================

    private String baseUrl() {

        return "http://127.0.0.1:" + port;
    }

    private HttpResponse<String> get(
            String path
    ) throws Exception {

        HttpRequest request = HttpRequest.newBuilder()
                .uri(URI.create(baseUrl() + path))
                .timeout(Duration.ofSeconds(15))
                .header("Accept", "application/json")
                .GET()
                .build();

        return client.send(
                request,
                HttpResponse.BodyHandlers.ofString()
        );
    }

    private HttpResponse<String> post(
            String path,
            Object body
    ) throws Exception {

        HttpRequest request = HttpRequest.newBuilder()
                .uri(URI.create(baseUrl() + path))
                .timeout(Duration.ofSeconds(15))
                .header(
                        "Content-Type",
                        "application/json"
                )
                .header(
                        "Accept",
                        "application/json, application/problem+json"
                )
                .POST(
                        HttpRequest.BodyPublishers.ofString(
                                jsonMapper.writeValueAsString(body)
                        )
                )
                .build();

        return client.send(
                request,
                HttpResponse.BodyHandlers.ofString()
        );
    }

    private Map<String, Object> parseResponse(
            HttpResponse<String> response,
            int expectedStatus
    ) {

        assertEquals(
                expectedStatus,
                response.statusCode(),
                response.body()
        );

        assertTrue(
                response.headers()
                        .firstValue("X-Request-ID")
                        .isPresent()
        );

        return jsonMapper.readValue(
                response.body(),
                new TypeReference<Map<String, Object>>() {}
        );
    }

    private long numberId(
            Map<String, Object> response,
            String key
    ) {

        return ((Number) response.get(key))
                .longValue();
    }

    private double number(
            Map<?, ?> response,
            String key
    ) {

        return ((Number) response.get(key))
                .doubleValue();
    }

    private long unusedNoradId() {

        long id;

        do {

            id = ThreadLocalRandom.current()
                    .nextLong(900000000L, 1000000000L);

        } while (
                satelliteRepository.existsById(id)
        );

        return id;
    }

    // ============================================
    // Create Test Fixture Through Real HTTP
    // ============================================

    private void createFixture(
            boolean invalidOrbit,
            boolean invisibleTarget
    ) throws Exception {

        long satelliteId = unusedNoradId();

        var satelliteResponse = post(
                "/api/v1/satellites",
                new SatelliteCreateRequest(
                        satelliteId,
                        "INTEGRATION-SAT-" + UUID.randomUUID(),
                        "1998-067A"
                )
        );

        noradId = numberId(
                parseResponse(satelliteResponse, 201),
                "noradId"
        );

        String rawData = invalidOrbit
                ? "INVALID OMM RECORD"
                : "ISS (ZARYA),1998-067A,"
                    + "2026-11-25T21:53:31.475904,"
                    + "15.49587810,.00074699,51.6316,"
                    + "219.7524,65.5575,294.6192,"
                    + "0,U," + noradId + ","
                    + "999,59682,.90971066E-4,.4667E-4,0";

        var orbitResponse = post(
                "/api/v1/orbital-elements",
                new OrbitalElementCreateRequest(
                        noradId,
                        OrbitFormat.OMM,
                        EPOCH,
                        51.6316,
                        0.00074699,
                        219.7524,
                        65.5575,
                        294.6192,
                        15.49587810,
                        0.90971066E-4,
                        "backend-integration-test.csv",
                        rawData
                )
        );

        orbitalId = numberId(
                parseResponse(orbitResponse, 201),
                "id"
        );

        String requestedTargetId =
                "INTEGRATION-" + UUID.randomUUID();

        var targetResponse = post(
                "/api/v1/astronomical-targets",
                new AstronomicalTargetCreateRequest(
                        requestedTargetId,
                        "Integration Test Target",
                        "GALAXY",
                        10.6847,
                        invisibleTarget ? -89.0 : 41.2690,
                        3.44
                )
        );

        targetId = (String) parseResponse(
                targetResponse,
                201
        ).get("targetId");

        var stationResponse = post(
                "/api/v1/observation-stations",
                new ObservationStationCreateRequest(
                        "INTEGRATION-STATION-" + UUID.randomUUID(),
                        36.8151,
                        127.1139,
                        0.0
                )
        );

        stationId = numberId(
                parseResponse(stationResponse, 201),
                "id"
        );
    }

    // ============================================
    // Submit Analysis Request
    // ============================================

    private void submitJob(
            boolean rectangular
    ) throws Exception {

        AstronomyAnalysisRequest request =
                new AstronomyAnalysisRequest(
                        List.of(orbitalId),
                        targetId,
                        stationId,
                        START_TIME,
                        START_TIME.plusSeconds(60),
                        20.0,
                        0.0,
                        1,
                        rectangular
                                ? "rectangular"
                                : "circular",
                        rectangular ? null : 3600.0,
                        rectangular ? 3600.0 : null,
                        rectangular ? 2400.0 : null,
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

        HttpResponse<String> response = post(
                "/api/v1/analysis/jobs/astronomy",
                request
        );

        Map<String, Object> job =
                parseResponse(response, 202);

        jobId = (String) job.get("id");

        assertNotNull(jobId);

        assertEquals(
                "PENDING",
                job.get("status")
        );

        assertEquals(
                "ASTRONOMY_INTERFERENCE",
                job.get("analysisType")
        );

        assertEquals(
                "/api/v1/analysis/jobs/" + jobId,
                response.headers()
                        .firstValue("Location")
                        .orElseThrow()
        );

        assertTrue(
                jobRepository.existsById(jobId)
        );
    }

    private Map<String, Object> getJob()
            throws Exception {

        return parseResponse(
                get("/api/v1/analysis/jobs/" + jobId),
                200
        );
    }

    private Map<?, ?> getReport()
            throws Exception {

        Map<String, Object> response =
                parseResponse(
                        get(
                                "/api/v1/analysis/jobs/"
                                        + jobId
                                        + "/result"
                        ),
                        200
                );

        assertEquals(
                jobId,
                response.get("jobId")
        );

        assertEquals(
                "1.0.0",
                response.get("schemaVersion")
        );

        return assertInstanceOf(
                Map.class,
                response.get("result")
        );
    }

    // ============================================
    // 1. Application Health
    // ============================================

    @Test
    void testApplicationHealth() throws Exception {

        Map<String, Object> health = parseResponse(
                get("/actuator/health"),
                200
        );

        assertEquals(
                "UP",
                health.get("status")
        );

        Map<String, Object> info = parseResponse(
                get("/api/v1/system/info"),
                200
        );

        assertEquals(
                "ORBIT-Lab",
                info.get("applicationName")
        );

        assertEquals(
                "RUNNING",
                info.get("status")
        );
    }

    // ============================================
    // 2. Complete Analysis Workflow
    // ============================================

    @Test
    void testCompleteAnalysisWorkflow()
            throws Exception {

        createFixture(false, false);

        submitJob(false);

        long start = System.nanoTime();

        assertTrue(worker.runJob(jobId));

        double workerMs =
                (System.nanoTime() - start)
                        / 1_000_000.0;

        Map<String, Object> job = getJob();

        assertEquals(
                "COMPLETED",
                job.get("status")
        );

        assertNotNull(job.get("startedAt"));

        assertNotNull(job.get("completedAt"));

        assertNull(job.get("errorMessage"));

        Map<?, ?> report = getReport();

        Map<?, ?> baseline = assertInstanceOf(
                Map.class,
                report.get("baseline")
        );

        Map<?, ?> recommended = assertInstanceOf(
                Map.class,
                report.get("recommended")
        );

        Map<?, ?> comparison = assertInstanceOf(
                Map.class,
                report.get("comparison")
        );

        Map<?, ?> optimization = assertInstanceOf(
                Map.class,
                report.get("optimization")
        );

        Map<?, ?> performance = assertInstanceOf(
                Map.class,
                report.get("performance")
        );

        Map<?, ?> target = assertInstanceOf(
                Map.class,
                report.get("target")
        );

        assertEquals(
                targetId,
                target.get("id")
        );

        assertEquals(
                14.25,
                number(
                        baseline,
                        "geometricOverlapSeconds"
                ),
                0.000001
        );

        assertEquals(
                0.0,
                number(
                        recommended,
                        "geometricOverlapSeconds"
                ),
                0.000001
        );

        assertEquals(
                100.0,
                number(
                        comparison,
                        "geometricReductionPercentage"
                ),
                0.000001
        );

        assertEquals(
                15.0,
                number(
                        comparison,
                        "recommendedDelaySeconds"
                ),
                0.000001
        );

        assertEquals(
                77.11171799,
                number(
                        comparison,
                        "objectiveImprovementPercentage"
                ),
                0.000001
        );

        assertEquals(
                9.0,
                number(
                        optimization,
                        "evaluatedCandidates"
                )
        );

        assertEquals(
                true,
                optimization.get("solutionFound")
        );

        assertEquals(
                true,
                optimization.get(
                        "exhaustiveSearchCompleted"
                )
        );

        assertTrue(
                resultRepository.existsByJob_Id(jobId)
        );

        System.out.printf(
                "[E2E] Job ID: %s%n",
                jobId
        );

        System.out.printf(
                "[E2E] Geometric reduction: %.2f%%%n",
                number(
                        comparison,
                        "geometricReductionPercentage"
                )
        );

        System.out.printf(
                "[E2E] C++ engine time: %.4f ms%n",
                number(
                        performance,
                        "executionMilliseconds"
                )
        );

        System.out.printf(
                "[E2E] Worker time: %.3f ms%n",
                workerMs
        );
    }

    // ============================================
    // 3. Rectangular Field of View
    // ============================================

    @Test
    void testRectangularAnalysisWorkflow()
            throws Exception {

        createFixture(false, false);

        submitJob(true);

        assertTrue(worker.runJob(jobId));

        assertEquals(
                "COMPLETED",
                getJob().get("status")
        );

        Map<?, ?> report = getReport();

        Map<?, ?> source = assertInstanceOf(
                Map.class,
                report.get("source")
        );

        assertTrue(
                source.get("description")
                        .toString()
                        .contains("rectangular")
        );

        assertTrue(
                resultRepository.existsByJob_Id(jobId)
        );
    }

    // ============================================
    // 4. Invalid Native Input
    // ============================================

    @Test
    void testFailedAnalysisWorkflow()
            throws Exception {

        createFixture(true, false);

        submitJob(false);

        assertTrue(worker.runJob(jobId));

        Map<String, Object> job = getJob();

        assertEquals(
                "FAILED",
                job.get("status")
        );

        assertNotNull(job.get("errorMessage"));

        assertNotNull(job.get("completedAt"));

        assertFalse(
                resultRepository.existsByJob_Id(jobId)
        );

        Map<String, Object> error =
                parseResponse(
                        get(
                                "/api/v1/analysis/jobs/"
                                        + jobId
                                        + "/result"
                        ),
                        404
                );

        assertEquals(
                "RESOURCE_NOT_FOUND",
                error.get("errorCode")
        );
    }

    // ============================================
    // 5. Valid Report Without Eligible Solution
    // ============================================

    @Test
    void testNoEligibleSolutionWorkflow()
            throws Exception {

        createFixture(false, true);

        submitJob(false);

        assertTrue(worker.runJob(jobId));

        assertEquals(
                "COMPLETED",
                getJob().get("status")
        );

        Map<?, ?> report = getReport();

        Map<?, ?> optimization = assertInstanceOf(
                Map.class,
                report.get("optimization")
        );

        assertEquals(
                false,
                optimization.get("solutionFound")
        );

        assertNull(report.get("recommended"));

        assertEquals(
                0.0,
                number(
                        optimization,
                        "eligibleCandidates"
                )
        );

        assertTrue(
                resultRepository.existsByJob_Id(jobId)
        );
    }

    // ============================================
    // 6. Duplicate Job Execution
    // ============================================

    @Test
    void testDuplicateExecutionPrevention()
            throws Exception {

        createFixture(false, false);

        submitJob(false);

        assertTrue(worker.runJob(jobId));

        assertEquals(
                "COMPLETED",
                getJob().get("status")
        );

        long resultId = resultRepository
                .findByJob_Id(jobId)
                .orElseThrow()
                .getId();

        assertFalse(worker.runJob(jobId));

        assertEquals(
                resultId,
                resultRepository
                        .findByJob_Id(jobId)
                        .orElseThrow()
                        .getId()
                        .longValue()
        );
    }

    // ============================================
    // 7. HTTP Validation & Request Tracing
    // ============================================

    @Test
    void testHttpValidationAndRequestTracing()
            throws Exception {

        HttpResponse<String> response = post(
                "/api/v1/satellites",
                Map.of(
                        "noradId", -1,
                        "name", ""
                )
        );

        Map<String, Object> error =
                parseResponse(response, 400);

        assertEquals(
                "VALIDATION_FAILED",
                error.get("errorCode")
        );

        assertEquals(
                response.headers()
                        .firstValue("X-Request-ID")
                        .orElseThrow(),
                error.get("requestId")
        );

        assertInstanceOf(
                List.class,
                error.get("errors")
        );
    }

    // ============================================
    // Clean Up Committed Test Records
    // ============================================

    @AfterEach
    void cleanUp() {

        if (jobId != null) {

            resultRepository
                    .findByJob_Id(jobId)
                    .ifPresent(resultRepository::delete);

            jobRepository.deleteById(jobId);
        }

        if (orbitalId != null) {

            orbitalRepository.deleteById(orbitalId);
        }

        if (targetId != null) {

            targetRepository.deleteById(targetId);
        }

        if (stationId != null) {

            stationRepository.deleteById(stationId);
        }

        if (noradId != null) {

            satelliteRepository.deleteById(noradId);
        }
    }
}