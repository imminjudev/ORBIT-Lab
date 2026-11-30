package com.orbitlab.backend;

import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.repository.*;

import jakarta.persistence.EntityManager;
import jakarta.persistence.PersistenceContext;

import org.junit.jupiter.api.Test;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.domain.PageRequest;
import org.springframework.transaction.annotation.Transactional;

import java.time.LocalDateTime;
import java.util.UUID;
import java.util.concurrent.ThreadLocalRandom;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest
@Transactional
class RepositoryTest {

    @Autowired
    private SatelliteRepository satelliteRepository;

    @Autowired
    private OrbitalElementRepository orbitalElementRepository;

    @Autowired
    private AstronomicalTargetRepository astronomicalTargetRepository;

    @Autowired
    private ObservationStationRepository observationStationRepository;

    @Autowired
    private AnalysisJobRepository analysisJobRepository;

    @Autowired
    private AnalysisResultRepository analysisResultRepository;

    @PersistenceContext
    private EntityManager entityManager;

    private static final LocalDateTime BASE_EPOCH =
            LocalDateTime.of(2026, 11, 26, 10, 0);

    // ============================================
    // Test Helper Methods
    // ============================================

    private Satellite createSatellite() {

        long noradId;

        do {
            noradId = ThreadLocalRandom.current()
                    .nextLong(900000000L, 1000000000L);

        } while (satelliteRepository.existsById(noradId));

        Satellite satellite = new Satellite(
                noradId,
                "TEST-SAT-" + UUID.randomUUID(),
                "TEST-001"
        );

        entityManager.persist(satellite);
        entityManager.flush();

        return satellite;
    }

    private OrbitalElement createOrbitalElement(
            Satellite satellite,
            LocalDateTime epoch,
            OrbitFormat format
    ) {

        OrbitalElement element = new OrbitalElement(
                satellite,
                format,
                epoch,
                51.64,
                0.0005,
                120.0,
                45.0,
                80.0,
                15.49,
                0.00001,
                "repository-test.csv",
                "TEST ORBIT DATA"
        );

        return orbitalElementRepository
                .saveAndFlush(element);
    }

    private AstronomicalTarget createTarget(
            Double magnitude
    ) {

        String id = "TEST-" + UUID.randomUUID();

        AstronomicalTarget target =
                new AstronomicalTarget(
                        id,
                        "TARGET-" + id,
                        "TEST-GALAXY",
                        10.6847,
                        41.2690,
                        magnitude
                );

        entityManager.persist(target);
        entityManager.flush();

        return target;
    }

    private ObservationStation createStation() {

        ObservationStation station =
                new ObservationStation(
                        "TEST-STATION-" + UUID.randomUUID(),
                        36.8151,
                        127.1139,
                        0.1
                );

        return observationStationRepository
                .saveAndFlush(station);
    }

    private AnalysisJob createJob(
            AnalysisType analysisType
    ) {

        AnalysisJob job = new AnalysisJob(
                analysisType,
                """
                {
                    "targetId": "M31",
                    "exposureSeconds": 20
                }
                """
        );

        entityManager.persist(job);
        entityManager.flush();

        return job;
    }

    private AnalysisResult createResult(
            AnalysisJob job
    ) {

        job.markRunning();

        AnalysisResult result = new AnalysisResult(
                job,
                "1.0.0",
                """
                {
                    "schemaVersion": "1.0.0",
                    "target": {
                        "id": "M31"
                    },
                    "comparison": {
                        "geometricReductionPercentage": 100
                    }
                }
                """,
                0.3918
        );

        result = analysisResultRepository
                .saveAndFlush(result);

        job.markCompleted();

        entityManager.flush();

        return result;
    }

    // ============================================
    // 1. Satellite Repository
    // ============================================

    @Test
    void testFindSatelliteByNoradId() {

        Satellite satellite = createSatellite();

        Long noradId = satellite.getNoradId();

        entityManager.clear();

        Satellite found = satelliteRepository
                .findByNoradId(noradId)
                .orElseThrow();

        assertEquals(
                satellite.getName(),
                found.getName()
        );

        assertTrue(
                satelliteRepository.existsByNoradId(noradId)
        );
    }

    @Test
    void testSearchSatelliteByName() {

        Satellite satellite = createSatellite();

        Page<Satellite> result =
                satelliteRepository
                        .findByNameContainingIgnoreCase(
                                satellite.getName().toLowerCase(
                                        java.util.Locale.ROOT
                                ),
                                PageRequest.of(0, 10)
                        );

        assertEquals(1L, result.getTotalElements());

        assertEquals(
                satellite.getNoradId(),
                result.getContent().get(0).getNoradId()
        );

        assertEquals(
                1L,
                satelliteRepository
                        .countByNameContainingIgnoreCase(
                                satellite.getName()
                        )
        );
    }

    // ============================================
    // 2. Orbital Element Repository
    // ============================================

    @Test
    void testFindLatestOrbitalElement() {

        Satellite satellite = createSatellite();

        createOrbitalElement(
                satellite,
                BASE_EPOCH,
                OrbitFormat.TLE
        );

        OrbitalElement latest = createOrbitalElement(
                satellite,
                BASE_EPOCH.plusDays(1),
                OrbitFormat.OMM
        );

        entityManager.clear();

        OrbitalElement found =
                orbitalElementRepository
                        .findFirstBySatellite_NoradIdOrderByEpochUtcDescIdDesc(
                                satellite.getNoradId()
                        )
                        .orElseThrow();

        assertEquals(latest.getId(), found.getId());

        assertEquals(
                OrbitFormat.OMM,
                found.getOrbitFormat()
        );

        assertEquals(
                2L,
                orbitalElementRepository
                        .countBySatellite_NoradId(
                                satellite.getNoradId()
                        )
        );
    }

    @Test
    void testFindOrbitalElementAtHistoricalEpoch() {

        Satellite satellite = createSatellite();

        OrbitalElement earlier = createOrbitalElement(
                satellite,
                BASE_EPOCH,
                OrbitFormat.TLE
        );

        createOrbitalElement(
                satellite,
                BASE_EPOCH.plusDays(1),
                OrbitFormat.OMM
        );

        OrbitalElement found =
                orbitalElementRepository
                        .findFirstBySatellite_NoradIdAndEpochUtcLessThanEqualOrderByEpochUtcDescIdDesc(
                                satellite.getNoradId(),
                                BASE_EPOCH.plusHours(12)
                        )
                        .orElseThrow();

        assertEquals(
                earlier.getId(),
                found.getId()
        );

        assertTrue(
                orbitalElementRepository
                        .findFirstBySatellite_NoradIdAndEpochUtcLessThanEqualOrderByEpochUtcDescIdDesc(
                                satellite.getNoradId(),
                                BASE_EPOCH.minusDays(1)
                        )
                        .isEmpty()
        );
    }

    @Test
    void testOrbitalElementPaginationAndRange() {

        Satellite satellite = createSatellite();

        OrbitalElement first = createOrbitalElement(
                satellite,
                BASE_EPOCH,
                OrbitFormat.TLE
        );

        createOrbitalElement(
                satellite,
                BASE_EPOCH.plusDays(1),
                OrbitFormat.OMM
        );

        OrbitalElement last = createOrbitalElement(
                satellite,
                BASE_EPOCH.plusDays(2),
                OrbitFormat.OMM
        );

        Page<OrbitalElement> history =
                orbitalElementRepository
                        .findBySatellite_NoradIdOrderByEpochUtcDescIdDesc(
                                satellite.getNoradId(),
                                PageRequest.of(0, 1)
                        );

        assertEquals(3L, history.getTotalElements());

        assertEquals(3, history.getTotalPages());

        assertEquals(
                last.getId(),
                history.getContent().get(0).getId()
        );

        Page<OrbitalElement> range =
                orbitalElementRepository
                        .findBySatellite_NoradIdAndEpochUtcBetweenOrderByEpochUtcAscIdAsc(
                                satellite.getNoradId(),
                                BASE_EPOCH,
                                BASE_EPOCH.plusDays(1),
                                PageRequest.of(0, 10)
                        );

        assertEquals(2L, range.getTotalElements());

        assertEquals(
                first.getId(),
                range.getContent().get(0).getId()
        );
    }

    // ============================================
    // 3. Astronomical Target Repository
    // ============================================

    @Test
    void testFindAstronomicalTarget() {

        AstronomicalTarget target = createTarget(3.44);

        entityManager.clear();

        AstronomicalTarget found =
                astronomicalTargetRepository
                        .findByTargetId(target.getTargetId())
                        .orElseThrow();

        assertEquals(
                target.getName(),
                found.getName()
        );

        Page<AstronomicalTarget> result =
                astronomicalTargetRepository
                        .findByNameContainingIgnoreCase(
                                target.getName(),
                                PageRequest.of(0, 10)
                        );

        assertEquals(1L, result.getTotalElements());
    }

    @Test
    void testSearchTargetByMagnitude() {

        AstronomicalTarget bright = createTarget(2.5);

        AstronomicalTarget faint = createTarget(9.0);

        Page<AstronomicalTarget> result =
                astronomicalTargetRepository
                        .findByApparentMagnitudeLessThanEqual(
                                4.0,
                                Pageable.unpaged()
                        );

        assertTrue(
                result.stream().anyMatch(
                        target -> target.getTargetId()
                                .equals(bright.getTargetId())
                )
        );

        assertFalse(
                result.stream().anyMatch(
                        target -> target.getTargetId()
                                .equals(faint.getTargetId())
                )
        );
    }

    // ============================================
    // 4. Observation Station Repository
    // ============================================

    @Test
    void testSearchObservationStation() {

        ObservationStation station = createStation();

        assertTrue(
                observationStationRepository
                        .existsByNameIgnoreCase(
                                station.getName()
                        )
        );

        Page<ObservationStation> result =
                observationStationRepository
                        .findByNameContainingIgnoreCase(
                                station.getName(),
                                PageRequest.of(0, 10)
                        );

        assertEquals(1L, result.getTotalElements());

        assertEquals(
                station.getId(),
                result.getContent().get(0).getId()
        );
    }

    @Test
    void testSearchObservationStationByCoordinates() {

        ObservationStation station = createStation();

        Page<ObservationStation> result =
                observationStationRepository
                        .findByLatitudeDegBetweenAndLongitudeDegBetween(
                                36.0,
                                37.0,
                                127.0,
                                128.0,
                                Pageable.unpaged()
                        );

        assertTrue(
                result.stream().anyMatch(
                        item -> item.getId()
                                .equals(station.getId())
                )
        );
    }

    // ============================================
    // 5. Analysis Job Repository
    // ============================================

    @Test
    void testFindPendingAnalysisJobs() {

        AnalysisJob pending = createJob(
                AnalysisType.ASTRONOMY_INTERFERENCE
        );

        AnalysisJob running = createJob(
                AnalysisType.ASTRONOMY_INTERFERENCE
        );

        running.markRunning();

        entityManager.flush();
        entityManager.clear();

        Page<AnalysisJob> result =
                analysisJobRepository
                        .findByStatusOrderByCreatedAtAscIdAsc(
                                AnalysisStatus.PENDING,
                                Pageable.unpaged()
                        );

        assertTrue(
                result.stream().anyMatch(
                        job -> job.getId()
                                .equals(pending.getId())
                )
        );

        assertFalse(
                result.stream().anyMatch(
                        job -> job.getId()
                                .equals(running.getId())
                )
        );
    }

    @Test
    void testFindAnalysisJobsByTypeAndStatus() {

        AnalysisJob completed = createJob(
                AnalysisType.ASTRONOMY_INTERFERENCE
        );

        completed.markRunning();
        completed.markCompleted();

        AnalysisJob differentType = createJob(
                AnalysisType.COLLISION_ANALYSIS
        );

        differentType.markRunning();
        differentType.markCompleted();

        entityManager.flush();
        entityManager.clear();

        Page<AnalysisJob> result =
                analysisJobRepository
                        .findByAnalysisTypeAndStatusOrderByCreatedAtDescIdDesc(
                                AnalysisType.ASTRONOMY_INTERFERENCE,
                                AnalysisStatus.COMPLETED,
                                Pageable.unpaged()
                        );

        assertTrue(
                result.stream().anyMatch(
                        job -> job.getId()
                                .equals(completed.getId())
                )
        );

        assertFalse(
                result.stream().anyMatch(
                        job -> job.getId()
                                .equals(differentType.getId())
                )
        );

        assertEquals(
                result.getTotalElements(),
                analysisJobRepository
                        .countByAnalysisTypeAndStatus(
                                AnalysisType.ASTRONOMY_INTERFERENCE,
                                AnalysisStatus.COMPLETED
                        )
        );
    }

    // ============================================
    // 6. Analysis Result Repository
    // ============================================

    @Test
    void testFindAnalysisResultByJobId() {

        AnalysisJob job = createJob(
                AnalysisType.ASTRONOMY_INTERFERENCE
        );

        AnalysisResult result = createResult(job);

        entityManager.clear();

        AnalysisResult found =
                analysisResultRepository
                        .findByJob_Id(job.getId())
                        .orElseThrow();

        assertEquals(
                result.getId(),
                found.getId()
        );

        assertEquals(
                "1.0.0",
                found.getSchemaVersion()
        );

        assertEquals(
                AnalysisStatus.COMPLETED,
                found.getJob().getStatus()
        );

        assertTrue(
                found.getResultJson().contains("M31")
        );

        assertTrue(
                analysisResultRepository
                        .existsByJob_Id(job.getId())
        );
    }

    @Test
    void testFindAnalysisResultsByTypeAndVersion() {

        AnalysisJob job = createJob(
                AnalysisType.ASTRONOMY_INTERFERENCE
        );

        AnalysisResult result = createResult(job);

        Page<AnalysisResult> byVersion =
                analysisResultRepository
                        .findBySchemaVersionOrderByCreatedAtDescIdDesc(
                                "1.0.0",
                                Pageable.unpaged()
                        );

        assertTrue(
                byVersion.stream().anyMatch(
                        item -> item.getId()
                                .equals(result.getId())
                )
        );

        Page<AnalysisResult> byType =
                analysisResultRepository
                        .findByJob_AnalysisTypeOrderByCreatedAtDescIdDesc(
                                AnalysisType.ASTRONOMY_INTERFERENCE,
                                Pageable.unpaged()
                        );

        assertTrue(
                byType.stream().anyMatch(
                        item -> item.getId()
                                .equals(result.getId())
                )
        );
    }
}