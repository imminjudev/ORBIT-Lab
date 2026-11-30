package com.orbitlab.backend;

import com.orbitlab.backend.dto.request.*;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.*;
import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.repository.*;
import com.orbitlab.backend.service.*;

import jakarta.persistence.EntityManager;
import jakarta.persistence.PersistenceContext;
import jakarta.validation.ConstraintViolationException;

import org.junit.jupiter.api.Test;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.data.domain.PageRequest;
import org.springframework.data.domain.Pageable;
import org.springframework.transaction.annotation.Transactional;

import java.time.Instant;
import java.util.List;
import java.util.UUID;
import java.util.concurrent.ThreadLocalRandom;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest
@Transactional
class ServiceLayerTest {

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
    private SatelliteRepository satelliteRepository;

    @Autowired
    private AnalysisJobRepository jobRepository;

    @Autowired
    private AnalysisResultRepository resultRepository;

    @PersistenceContext
    private EntityManager entityManager;

    private static final Instant BASE_TIME =
            Instant.parse("2026-11-26T10:49:05Z");

    // ============================================
    // Helper Methods
    // ============================================

    private long unusedNoradId() {

        long id;

        do {

            id = ThreadLocalRandom.current()
                    .nextLong(900000000L, 1000000000L);

        } while (satelliteRepository.existsById(id));

        return id;
    }

    private SatelliteResponse createSatellite() {

        return satelliteService.createSatellite(
                new SatelliteCreateRequest(
                        unusedNoradId(),
                        "TEST-SAT-" + UUID.randomUUID(),
                        "TEST-001"
                )
        );
    }

    private OrbitalElementCreateRequest orbitRequest(
            Long noradId,
            Instant epoch,
            OrbitFormat format
    ) {

        return new OrbitalElementCreateRequest(
                noradId,
                format,
                epoch,
                51.64,
                0.0005,
                120.0,
                45.0,
                80.0,
                15.49,
                0.00001,
                "test.csv",
                "TEST ORBIT DATA"
        );
    }

    private OrbitalElementResponse createOrbit(
            Long noradId,
            Instant epoch,
            OrbitFormat format
    ) {

        return orbitalService.createOrbitalElement(
                orbitRequest(
                        noradId,
                        epoch,
                        format
                )
        );
    }

    private AstronomicalTargetResponse createTarget() {

        String id = "TEST-" + UUID.randomUUID();

        return targetService.createTarget(
                new AstronomicalTargetCreateRequest(
                        id,
                        "TARGET-" + id,
                        "GALAXY",
                        10.6847,
                        41.2690,
                        3.44
                )
        );
    }

    private ObservationStationResponse createStation() {

        return stationService.createStation(
                new ObservationStationCreateRequest(
                        "TEST-STATION-" + UUID.randomUUID(),
                        36.8151,
                        127.1139,
                        0.1
                )
        );
    }

    private AstronomyAnalysisRequest analysisRequest(
            List<Long> orbitalIds,
            String targetId,
            Long stationId
    ) {

        return new AstronomyAnalysisRequest(
                orbitalIds,
                targetId,
                stationId,
                BASE_TIME,
                BASE_TIME.plusSeconds(60),
                20.0,
                0.0,
                1,
                "circular",
                60.0,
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
    }

    private AnalysisJobResponse createJob() {

        SatelliteResponse satellite = createSatellite();

        OrbitalElementResponse orbit = createOrbit(
                satellite.noradId(),
                BASE_TIME,
                OrbitFormat.OMM
        );

        return analysisService.createAstronomyJob(
                analysisRequest(
                        List.of(orbit.id()),
                        createTarget().targetId(),
                        createStation().id()
                )
        );
    }

    // ============================================
    // 1. Satellite Service
    // ============================================

    @Test
    void testCreateAndGetSatellite() {

        SatelliteResponse created = createSatellite();

        entityManager.clear();

        SatelliteResponse found =
                satelliteService.getSatellite(
                        created.noradId()
                );

        assertEquals(
                created.noradId(),
                found.noradId()
        );

        assertEquals(
                created.name(),
                found.name()
        );

        assertNotNull(found.createdAt());

        PageResponse<SatelliteResponse> page =
                satelliteService.getSatellites(
                        created.name(),
                        PageRequest.of(0, 10)
                );

        assertEquals(1L, page.totalElements());
    }

    @Test
    void testDuplicateSatellite() {

        SatelliteResponse satellite = createSatellite();

        assertThrows(
                DuplicateResourceException.class,
                () -> satelliteService.createSatellite(
                        new SatelliteCreateRequest(
                                satellite.noradId(),
                                "Duplicate Satellite",
                                null
                        )
                )
        );
    }

    @Test
    void testSatelliteNotFound() {

        long missingId = unusedNoradId();

        assertThrows(
                ResourceNotFoundException.class,
                () -> satelliteService.getSatellite(
                        missingId
                )
        );
    }

    @Test
    void testServiceRequestValidation() {

        SatelliteCreateRequest invalid =
                new SatelliteCreateRequest(
                        -1L,
                        "",
                        null
                );

        assertThrows(
                ConstraintViolationException.class,
                () -> satelliteService.createSatellite(
                        invalid
                )
        );
    }

    // ============================================
    // 2. Orbital Element Service
    // ============================================

    @Test
    void testCreateAndGetOrbitalElements() {

        SatelliteResponse satellite = createSatellite();

        OrbitalElementResponse earlier = createOrbit(
                satellite.noradId(),
                BASE_TIME,
                OrbitFormat.OMM
        );

        OrbitalElementResponse latest = createOrbit(
                satellite.noradId(),
                BASE_TIME.plusSeconds(3600),
                OrbitFormat.OMM
        );

        entityManager.clear();

        OrbitalElementResponse found =
                orbitalService.getOrbitalElement(
                        earlier.id()
                );

        assertEquals(
                BASE_TIME,
                found.epochUtc()
        );

        assertEquals(
                satellite.name(),
                found.satelliteName()
        );

        OrbitalElementResponse latestFound =
                orbitalService.getLatestOrbitalElement(
                        satellite.noradId()
                );

        assertEquals(
                latest.id(),
                latestFound.id()
        );

        OrbitalElementResponse historical =
                orbitalService.getOrbitalElementAtEpoch(
                        satellite.noradId(),
                        BASE_TIME.plusSeconds(1800)
                );

        assertEquals(
                earlier.id(),
                historical.id()
        );

        PageResponse<OrbitalElementResponse> page =
                orbitalService.getSatelliteOrbitalElements(
                        satellite.noradId(),
                        PageRequest.of(0, 10)
                );

        assertEquals(2L, page.totalElements());

        assertEquals(
                latest.id(),
                page.content().get(0).id()
        );
    }

    @Test
    void testOrbitalElementMissingSatellite() {

        OrbitalElementCreateRequest request =
                orbitRequest(
                        unusedNoradId(),
                        BASE_TIME,
                        OrbitFormat.OMM
                );

        assertThrows(
                ResourceNotFoundException.class,
                () -> orbitalService
                        .createOrbitalElement(request)
        );
    }

    // ============================================
    // 3. Astronomical Target Service
    // ============================================

    @Test
    void testCreateAndGetTarget() {

        AstronomicalTargetResponse created =
                createTarget();

        entityManager.clear();

        AstronomicalTargetResponse found =
                targetService.getTarget(
                        created.targetId()
                );

        assertEquals(
                created.targetId(),
                found.targetId()
        );

        assertEquals(
                10.6847,
                found.rightAscensionDeg(),
                0.000001
        );

        assertEquals(
                41.2690,
                found.declinationDeg(),
                0.000001
        );

        PageResponse<AstronomicalTargetResponse> page =
                targetService.getTargetsByType(
                        "GALAXY",
                        Pageable.unpaged()
                );

        assertTrue(
                page.content().stream().anyMatch(
                        target -> target.targetId()
                                .equals(created.targetId())
                )
        );
    }

    // ============================================
    // 4. Observation Station Service
    // ============================================

    @Test
    void testCreateAndGetStation() {

        ObservationStationResponse created =
                createStation();

        entityManager.clear();

        ObservationStationResponse found =
                stationService.getStation(
                        created.id()
                );

        assertEquals(
                created.name(),
                found.name()
        );

        assertEquals(
                36.8151,
                found.latitudeDeg(),
                0.000001
        );

        assertEquals(
                127.1139,
                found.longitudeDeg(),
                0.000001
        );

        assertEquals(
                0.1,
                found.altitudeKm(),
                0.000001
        );
    }

    // ============================================
    // 5. Analysis Service
    // ============================================

    @Test
    void testCreateAstronomyJob() {

        AnalysisJobResponse created = createJob();

        entityManager.clear();

        AnalysisJobResponse found =
                analysisService.getJob(
                        created.id()
                );

        assertEquals(
                AnalysisStatus.PENDING,
                found.status()
        );

        assertEquals(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                found.analysisType()
        );

        assertDoesNotThrow(
                () -> UUID.fromString(found.id())
        );

        assertNull(found.startedAt());

        assertNull(found.completedAt());

        assertEquals(
                "balanced",
                found.request().get("objective")
        );

        assertEquals(
                20.0,
                ((Number) found.request()
                        .get("exposureSeconds"))
                        .doubleValue(),
                0.000001
        );

        assertFalse(
                found.request().containsKey(
                        "timeWindowValid"
                )
        );

        PageResponse<AnalysisJobResponse> jobs =
                analysisService.getJobs(
                        AnalysisType.ASTRONOMY_INTERFERENCE,
                        AnalysisStatus.PENDING,
                        Pageable.unpaged()
                );

        assertTrue(
                jobs.content().stream().anyMatch(
                        job -> job.id()
                                .equals(created.id())
                )
        );
    }

    @Test
    void testAnalysisMissingOrbitalElement() {

        AstronomyAnalysisRequest request =
                analysisRequest(
                        List.of(Long.MAX_VALUE),
                        createTarget().targetId(),
                        createStation().id()
                );

        assertThrows(
                ResourceNotFoundException.class,
                () -> analysisService
                        .createAstronomyJob(request)
        );
    }

    @Test
    void testAnalysisDuplicateSatellite() {

        SatelliteResponse satellite =
                createSatellite();

        OrbitalElementResponse first = createOrbit(
                satellite.noradId(),
                BASE_TIME,
                OrbitFormat.OMM
        );

        OrbitalElementResponse second = createOrbit(
                satellite.noradId(),
                BASE_TIME.plusSeconds(60),
                OrbitFormat.OMM
        );

        AstronomyAnalysisRequest request =
                analysisRequest(
                        List.of(first.id(), second.id()),
                        createTarget().targetId(),
                        createStation().id()
                );

        assertThrows(
                InvalidRequestException.class,
                () -> analysisService
                        .createAstronomyJob(request)
        );
    }

    @Test
    void testAnalysisMixedOrbitFormats() {

        SatelliteResponse firstSatellite =
                createSatellite();

        SatelliteResponse secondSatellite =
                createSatellite();

        OrbitalElementResponse omm = createOrbit(
                firstSatellite.noradId(),
                BASE_TIME,
                OrbitFormat.OMM
        );

        OrbitalElementResponse tle = createOrbit(
                secondSatellite.noradId(),
                BASE_TIME,
                OrbitFormat.TLE
        );

        AstronomyAnalysisRequest request =
                analysisRequest(
                        List.of(omm.id(), tle.id()),
                        createTarget().targetId(),
                        createStation().id()
                );

        assertThrows(
                InvalidRequestException.class,
                () -> analysisService
                        .createAstronomyJob(request)
        );
    }

    @Test
    void testGetAnalysisResult() {

        AnalysisJobResponse created = createJob();

        AnalysisJob job = jobRepository
                .findById(created.id())
                .orElseThrow();

        job.markRunning();

        AnalysisResult result = new AnalysisResult(
                job,
                "1.0.0",
                """
                {
                    "schemaVersion": "1.0.0",
                    "comparison": {
                        "geometricReductionPercentage": 100
                    }
                }
                """,
                0.3918
        );

        resultRepository.saveAndFlush(result);

        job.markCompleted();

        entityManager.flush();
        entityManager.clear();

        AnalysisResultResponse found =
                analysisService.getResult(
                        created.id()
                );

        assertEquals(
                created.id(),
                found.jobId()
        );

        assertEquals(
                "1.0.0",
                found.schemaVersion()
        );

        assertEquals(
                0.3918,
                found.executionTimeMs(),
                0.000001
        );

        assertInstanceOf(
                java.util.Map.class,
                found.result().get("comparison")
        );

        AnalysisJobResponse completed =
                analysisService.getJob(
                        created.id()
                );

        assertEquals(
                AnalysisStatus.COMPLETED,
                completed.status()
        );

        assertNotNull(completed.completedAt());
    }

    @Test
    void testAnalysisResultNotFound() {

        AnalysisJobResponse job = createJob();

        assertThrows(
                ResourceNotFoundException.class,
                () -> analysisService.getResult(
                        job.id()
                )
        );
    }
}