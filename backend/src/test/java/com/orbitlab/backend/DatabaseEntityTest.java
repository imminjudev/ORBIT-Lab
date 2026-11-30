package com.orbitlab.backend;

import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.*;

import jakarta.persistence.EntityManager;
import jakarta.persistence.PersistenceContext;

import org.junit.jupiter.api.Test;

import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.transaction.annotation.Transactional;

import java.time.LocalDateTime;
import java.util.UUID;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest
@Transactional
class DatabaseEntityTest {

    @PersistenceContext
    private EntityManager entityManager;

    // 1. Satellite Entity
    @Test
    void testSatellitePersistence() {

        Satellite satellite = new Satellite(
                999999999L,
                "TEST SATELLITE",
                "TEST-001"
        );

        entityManager.persist(satellite);
        entityManager.flush();
        entityManager.clear();

        Satellite found = entityManager.find(
                Satellite.class,
                999999999L
        );

        assertNotNull(found);

        assertEquals(
                "TEST SATELLITE",
                found.getName()
        );
    }

    // 2. OrbitalElement Entity
    @Test
    void testOrbitalElementPersistence() {

        Satellite satellite = new Satellite(
                999999998L,
                "TEST ORBIT SATELLITE",
                null
        );

        entityManager.persist(satellite);

        LocalDateTime epoch = LocalDateTime.of(
                2026, 11, 26, 10, 0
        );

        OrbitalElement element = new OrbitalElement(
                satellite,
                OrbitFormat.OMM,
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

        entityManager.persist(element);

        entityManager.flush();

        Long id = element.getId();

        entityManager.clear();

        OrbitalElement found = entityManager.find(
                OrbitalElement.class,
                id
        );

        assertNotNull(found);

        assertEquals(
                OrbitFormat.OMM,
                found.getOrbitFormat()
        );

        assertEquals(
                999999998L,
                found.getSatellite().getNoradId()
        );

        assertEquals(epoch, found.getEpochUtc());

        assertEquals(
                15.49,
                found.getMeanMotionRevPerDay(),
                0.000001
        );
    }

    // 3. AstronomicalTarget Entity
    @Test
    void testAstronomicalTargetPersistence() {

        String targetId =
                "TEST-" + UUID.randomUUID();

        AstronomicalTarget target =
                new AstronomicalTarget(
                        targetId,
                        "Test Andromeda Galaxy",
                        "GALAXY",
                        10.6847,
                        41.2690,
                        3.44
                );

        entityManager.persist(target);
        entityManager.flush();
        entityManager.clear();

        AstronomicalTarget found = entityManager.find(
                AstronomicalTarget.class,
                targetId
        );

        assertNotNull(found);

        assertEquals(
                "GALAXY",
                found.getTargetType()
        );

        assertEquals(
                10.6847,
                found.getRightAscensionDeg(),
                0.000001
        );
    }

    // 4. ObservationStation Entity
    @Test
    void testObservationStationPersistence() {

        ObservationStation station =
                new ObservationStation(
                        "TEST STATION",
                        36.8151,
                        127.1139,
                        0.1
                );

        entityManager.persist(station);
        entityManager.flush();

        Long id = station.getId();

        entityManager.clear();

        ObservationStation found = entityManager.find(
                ObservationStation.class,
                id
        );

        assertNotNull(found);

        assertEquals(
                36.8151,
                found.getLatitudeDeg(),
                0.000001
        );

        assertEquals(
                127.1139,
                found.getLongitudeDeg(),
                0.000001
        );
    }

    // 5. AnalysisJob Entity
    @Test
    void testAnalysisJobPersistence() {

        AnalysisJob job = new AnalysisJob(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                """
                {
                    "targetId": "M31",
                    "exposureSeconds": 20
                }
                """
        );

        entityManager.persist(job);
        entityManager.flush();

        String id = job.getId();

        entityManager.clear();

        AnalysisJob found = entityManager.find(
                AnalysisJob.class,
                id
        );

        assertNotNull(found);

        assertEquals(
                AnalysisStatus.PENDING,
                found.getStatus()
        );

        assertEquals(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                found.getAnalysisType()
        );

        assertTrue(
                found.getRequestJson().contains("M31")
        );

        Object jsonType = entityManager.createNativeQuery(
                """
                SELECT JSON_TYPE(request_json)
                FROM analysis_jobs
                WHERE id = :id
                """
        )
        .setParameter("id", id)
        .getSingleResult();

        assertEquals("OBJECT", jsonType);
    }

    // 6. AnalysisJob 상태 전환
    @Test
    void testAnalysisJobStatusTransition() {

        AnalysisJob job = new AnalysisJob(
                AnalysisType.COLLISION_ANALYSIS,
                "{}"
        );

        entityManager.persist(job);

        assertEquals(
                AnalysisStatus.PENDING,
                job.getStatus()
        );

        job.markRunning();

        assertNotNull(job.getStartedAt());

        job.markCompleted();

        entityManager.flush();

        String id = job.getId();

        entityManager.clear();

        AnalysisJob found = entityManager.find(
                AnalysisJob.class,
                id
        );

        assertEquals(
                AnalysisStatus.COMPLETED,
                found.getStatus()
        );

        assertNotNull(found.getCompletedAt());
    }

    // 7. AnalysisResult Entity 및 JSON 저장
    @Test
    void testAnalysisResultPersistence() {

        AnalysisJob job = new AnalysisJob(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                """
                {
                    "targetId": "M31"
                }
                """
        );

        job.markRunning();

        entityManager.persist(job);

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

        entityManager.persist(result);

        job.markCompleted();

        entityManager.flush();

        Long resultId = result.getId();

        String jobId = job.getId();

        entityManager.clear();

        AnalysisResult found = entityManager.find(
                AnalysisResult.class,
                resultId
        );

        assertNotNull(found);

        assertEquals(
                jobId,
                found.getJob().getId()
        );

        assertEquals(
                "1.0.0",
                found.getSchemaVersion()
        );

        assertEquals(
                0.3918,
                found.getExecutionTimeMs(),
                0.000001
        );

        assertEquals(
                AnalysisStatus.COMPLETED,
                found.getJob().getStatus()
        );

        Object jsonType = entityManager.createNativeQuery(
                """
                SELECT JSON_TYPE(result_json)
                FROM analysis_results
                WHERE id = :id
                """
        )
        .setParameter("id", resultId)
        .getSingleResult();

        assertEquals("OBJECT", jsonType);

        Object targetId = entityManager.createNativeQuery(
                """
                SELECT JSON_UNQUOTE(
                    JSON_EXTRACT(result_json, '$.target.id')
                )
                FROM analysis_results
                WHERE id = :id
                """
        )
        .setParameter("id", resultId)
        .getSingleResult();

        assertEquals("M31", targetId);
    }

    // 8. 잘못된 상태 전환 검증
    @Test
    void testInvalidStatusTransition() {

        AnalysisJob job = new AnalysisJob(
                AnalysisType.ORBIT_PROPAGATION,
                "{}"
        );

        assertThrows(
                IllegalStateException.class,
                job::markCompleted
        );

        job.markRunning();

        assertThrows(
                IllegalStateException.class,
                job::markRunning
        );

        job.markFailed("TEST ERROR");

        assertEquals(
                AnalysisStatus.FAILED,
                job.getStatus()
        );

        assertEquals(
                "TEST ERROR",
                job.getErrorMessage()
        );

        assertThrows(
                IllegalStateException.class,
                job::markCompleted
        );
    }
}