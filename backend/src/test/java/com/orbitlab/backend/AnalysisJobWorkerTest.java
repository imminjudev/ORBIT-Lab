package com.orbitlab.backend;

import com.orbitlab.backend.dto.request.*;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.repository.*;
import com.orbitlab.backend.service.*;
import com.orbitlab.backend.service.job.*;

import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.Test;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;

import java.time.Instant;
import java.util.List;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.ThreadLocalRandom;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest(properties = "orbitlab.jobs.enabled=false")
class AnalysisJobWorkerTest {

    @Autowired
    private SatelliteService satelliteService;

    @Autowired
    private OrbitalElementService orbitalService;

    @Autowired
    private AstronomicalTargetService targetService;

    @Autowired
    private ObservationStationService stationService;

    @Autowired
    private AnalysisService analysisService;

    @Autowired
    private AnalysisJobWorker worker;

    @Autowired
    private AnalysisJobTransactions transactions;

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
    // Test Data Creation
    // ============================================

    private long unusedNoradId() {

        long id;

        do {

            id = ThreadLocalRandom.current()
                    .nextLong(900000000L, 1000000000L);

        } while (satelliteRepository.existsById(id));

        return id;
    }

    private String createOmmRecord(long satelliteId) {

        return "ISS (ZARYA),1998-067A,"
                + "2026-11-25T21:53:31.475904,"
                + "15.49587810,.00074699,51.6316,"
                + "219.7524,65.5575,294.6192,"
                + "0,U," + satelliteId + ","
                + "999,59682,.90971066E-4,.4667E-4,0";
    }

    private void createFixture(
            boolean invalidRawData
    ) {

        noradId = satelliteService.createSatellite(
                new SatelliteCreateRequest(
                        unusedNoradId(),
                        "TEST-SAT-" + UUID.randomUUID(),
                        "1998-067A"
                )
        ).noradId();

        String rawData = invalidRawData
                ? "INVALID OMM DATA"
                : createOmmRecord(noradId);

        orbitalId = orbitalService.createOrbitalElement(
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
                        "job-worker-test.csv",
                        rawData
                )
        ).id();

        targetId = targetService.createTarget(
                new AstronomicalTargetCreateRequest(
                        "TEST-" + UUID.randomUUID(),
                        "Test Andromeda Galaxy",
                        "GALAXY",
                        10.6847,
                        41.2690,
                        3.44
                )
        ).targetId();

        stationId = stationService.createStation(
                new ObservationStationCreateRequest(
                        "TEST-STATION-" + UUID.randomUUID(),
                        36.8151,
                        127.1139,
                        0.0
                )
        ).id();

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

        AnalysisJobResponse job =
                analysisService.createAstronomyJob(
                        request
                );

        jobId = job.id();

        assertEquals(
                AnalysisStatus.PENDING,
                job.status()
        );
    }

    // ============================================
    // 1. Actual End-to-End Execution
    // ============================================

    @Test
    void testExecuteAndStoreAnalysisJob() {

        createFixture(false);

        assertTrue(worker.runJob(jobId));

        AnalysisJobResponse job =
                analysisService.getJob(jobId);

        assertEquals(
                AnalysisStatus.COMPLETED,
                job.status()
        );

        assertNotNull(job.startedAt());

        assertNotNull(job.completedAt());

        assertNull(job.errorMessage());

        AnalysisResultResponse result =
                analysisService.getResult(jobId);

        assertEquals(jobId, result.jobId());

        assertEquals(
                "1.0.0",
                result.schemaVersion()
        );

        assertNotNull(result.executionTimeMs());

        assertTrue(result.executionTimeMs() >= 0);

        assertInstanceOf(
                Map.class,
                result.result().get("comparison")
        );

        Map<?, ?> comparison =
                (Map<?, ?>) result.result()
                        .get("comparison");

        Number reduction =
                (Number) comparison.get(
                        "geometricReductionPercentage"
                );

        assertEquals(
                100.0,
                reduction.doubleValue(),
                0.000001
        );

        Map<?, ?> target =
                (Map<?, ?>) result.result()
                        .get("target");

        assertEquals(
                targetId,
                target.get("id")
        );

        assertTrue(
                resultRepository.existsByJob_Id(jobId)
        );

        System.out.println(
                "[JOB] ID: " + jobId
        );

        System.out.println(
                "[JOB] Status: " + job.status()
        );

        System.out.println(
                "[JOB] Result ID: " + result.id()
        );

        System.out.println(
                "[JOB] Geometric reduction: "
                        + reduction + "%"
        );

        System.out.println(
                "[JOB] Engine execution time: "
                        + result.executionTimeMs()
                        + " ms"
        );
    }

    // ============================================
    // 2. Prevent Duplicate Execution
    // ============================================

    @Test
    void testCompletedJobCannotRunAgain() {

        createFixture(false);

        assertTrue(worker.runJob(jobId));

        AnalysisResultResponse first =
                analysisService.getResult(jobId);

        assertFalse(worker.runJob(jobId));

        AnalysisResultResponse second =
                analysisService.getResult(jobId);

        assertEquals(
                first.id(),
                second.id()
        );

        assertEquals(
                AnalysisStatus.COMPLETED,
                analysisService.getJob(jobId).status()
        );
    }

    // ============================================
    // 3. Failed Input Preparation
    // ============================================

    @Test
    void testInvalidOrbitalDataMarksJobFailed() {

        createFixture(true);

        assertTrue(worker.runJob(jobId));

        AnalysisJobResponse job =
                analysisService.getJob(jobId);

        assertEquals(
                AnalysisStatus.FAILED,
                job.status()
        );

        assertNotNull(job.startedAt());

        assertNotNull(job.completedAt());

        assertNotNull(job.errorMessage());

        assertFalse(
                resultRepository.existsByJob_Id(jobId)
        );

        assertFalse(worker.runJob(jobId));
    }

    // ============================================
    // 4. Claim Running Job
    // ============================================

    @Test
    void testJobCanOnlyBeClaimedOnce() {

        createFixture(false);

        assertTrue(
                transactions.claim(jobId).isPresent()
        );

        assertTrue(
                transactions.claim(jobId).isEmpty()
        );

        assertFalse(worker.runJob(jobId));

        AnalysisJobResponse job =
                analysisService.getJob(jobId);

        assertEquals(
                AnalysisStatus.RUNNING,
                job.status()
        );

        transactions.fail(
                jobId,
                "TEST CLEANUP"
        );

        assertEquals(
                AnalysisStatus.FAILED,
                analysisService.getJob(jobId).status()
        );
    }

    // ============================================
    // 5. Unknown Job
    // ============================================

    @Test
    void testUnknownJobIsNotExecuted() {

        assertFalse(
                worker.runJob(
                        UUID.randomUUID().toString()
                )
        );
    }

    // ============================================
    // Database Cleanup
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