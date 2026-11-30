package com.orbitlab.backend;

import com.orbitlab.backend.dto.request.*;
import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.repository.*;
import com.orbitlab.backend.service.*;

import org.junit.jupiter.api.Test;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.boot.webmvc.test.autoconfigure.AutoConfigureMockMvc;
import org.springframework.http.MediaType;
import org.springframework.test.web.servlet.MockMvc;
import org.springframework.transaction.annotation.Transactional;

import tools.jackson.databind.json.JsonMapper;

import java.time.Instant;
import java.util.List;
import java.util.UUID;
import java.util.concurrent.ThreadLocalRandom;

import static org.springframework.test.web.servlet.request.MockMvcRequestBuilders.*;
import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.*;

@SpringBootTest
@AutoConfigureMockMvc
@Transactional
class ControllerTest {

    private static final String API = "/api/v1";

    private static final Instant BASE_TIME =
            Instant.parse("2026-11-26T10:49:05Z");

    @Autowired
    private MockMvc mockMvc;

    @Autowired
    private JsonMapper jsonMapper;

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

    private String toJson(Object value) {

        return jsonMapper.writeValueAsString(value);
    }

    private SatelliteCreateRequest satelliteRequest() {

        return new SatelliteCreateRequest(
                unusedNoradId(),
                "TEST-SAT-" + UUID.randomUUID(),
                "TEST-001"
        );
    }

    private long createSatellite() {

        return satelliteService
                .createSatellite(satelliteRequest())
                .noradId();
    }

    private OrbitalElementCreateRequest orbitRequest(
            long noradId,
            Instant epoch
    ) {

        return new OrbitalElementCreateRequest(
                noradId,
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
    }

    private long createOrbit(long noradId) {

        return orbitalService
                .createOrbitalElement(
                        orbitRequest(noradId, BASE_TIME)
                )
                .id();
    }

    private String createTarget() {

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
        ).targetId();
    }

    private long createStation() {

        return stationService.createStation(
                new ObservationStationCreateRequest(
                        "TEST-STATION-" + UUID.randomUUID(),
                        36.8151,
                        127.1139,
                        0.1
                )
        ).id();
    }

    private AstronomyAnalysisRequest analysisRequest(
            List<Long> orbitalIds
    ) {

        return new AstronomyAnalysisRequest(
                orbitalIds,
                createTarget(),
                createStation(),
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

    // ============================================
    // 1. Satellite API
    // ============================================

    @Test
    void testCreateAndGetSatellite() throws Exception {

        SatelliteCreateRequest request =
                satelliteRequest();

        mockMvc.perform(
                post(API + "/satellites")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isCreated())
        .andExpect(header().string(
                "Location",
                API + "/satellites/" + request.noradId()
        ))
        .andExpect(jsonPath("$.noradId")
                .value(request.noradId()))
        .andExpect(jsonPath("$.name")
                .value(request.name()));

        mockMvc.perform(
                get(
                        API + "/satellites/{id}",
                        request.noradId()
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.name")
                .value(request.name()));

        mockMvc.perform(
                get(API + "/satellites")
                        .param("keyword", request.name())
                        .param("page", "0")
                        .param("size", "10")
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.totalElements").value(1))
        .andExpect(jsonPath("$.content[0].noradId")
                .value(request.noradId()));
    }

    @Test
    void testDuplicateSatellite() throws Exception {

        long noradId = createSatellite();

        SatelliteCreateRequest request =
                new SatelliteCreateRequest(
                        noradId,
                        "Duplicate Satellite",
                        null
                );

        mockMvc.perform(
                post(API + "/satellites")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isConflict())
        .andExpect(jsonPath("$.status").value(409));
    }

    @Test
    void testInvalidSatelliteRequest() throws Exception {

        SatelliteCreateRequest request =
                new SatelliteCreateRequest(
                        -1L,
                        "",
                        null
                );

        mockMvc.perform(
                post(API + "/satellites")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isBadRequest());
    }

    @Test
    void testSatelliteNotFound() throws Exception {

        mockMvc.perform(
                get(
                        API + "/satellites/{id}",
                        unusedNoradId()
                )
        )
        .andExpect(status().isNotFound())
        .andExpect(jsonPath("$.status").value(404));
    }

    @Test
    void testInvalidPagination() throws Exception {

        mockMvc.perform(
                get(API + "/satellites")
                        .param("page", "-1")
        )
        .andExpect(status().isBadRequest());

        mockMvc.perform(
                get(API + "/satellites")
                        .param("size", "101")
        )
        .andExpect(status().isBadRequest());
    }

    // ============================================
    // 2. Orbital Element API
    // ============================================

    @Test
    void testOrbitalElementEndpoints() throws Exception {

        long noradId = createSatellite();

        long earlierId = createOrbit(noradId);

        OrbitalElementCreateRequest request =
                orbitRequest(
                        noradId,
                        BASE_TIME.plusSeconds(3600)
                );

        mockMvc.perform(
                post(API + "/orbital-elements")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isCreated())
        .andExpect(jsonPath("$.noradId").value(noradId))
        .andExpect(jsonPath("$.orbitFormat").value("OMM"))
        .andExpect(jsonPath("$.id").isNumber());

        mockMvc.perform(
                get(
                        API + "/orbital-elements/{id}",
                        earlierId
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.id").value(earlierId));

        mockMvc.perform(
                get(
                        API + "/satellites/{id}/orbital-elements",
                        noradId
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.totalElements").value(2))
        .andExpect(jsonPath("$.content[1].id")
                .value(earlierId));

        mockMvc.perform(
                get(
                        API + "/satellites/{id}/orbital-elements/latest",
                        noradId
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.noradId").value(noradId))
        .andExpect(jsonPath("$.epochUtc")
                .value(BASE_TIME.plusSeconds(3600).toString()));

        mockMvc.perform(
                get(
                        API + "/satellites/{id}/orbital-elements/at-epoch",
                        noradId
                )
                .param(
                        "epochUtc",
                        BASE_TIME.plusSeconds(1800).toString()
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.id").value(earlierId));
    }

    // ============================================
    // 3. Astronomical Target API
    // ============================================

    @Test
    void testAstronomicalTargetEndpoints() throws Exception {

        String targetId = "TEST-" + UUID.randomUUID();

        AstronomicalTargetCreateRequest request =
                new AstronomicalTargetCreateRequest(
                        targetId,
                        "TARGET-" + targetId,
                        "GALAXY",
                        10.6847,
                        41.2690,
                        3.44
                );

        mockMvc.perform(
                post(API + "/astronomical-targets")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isCreated())
        .andExpect(jsonPath("$.targetId").value(targetId));

        mockMvc.perform(
                get(
                        API + "/astronomical-targets/{id}",
                        targetId
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.targetType").value("GALAXY"));

        mockMvc.perform(
                get(API + "/astronomical-targets")
                        .param("keyword", targetId)
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.totalElements").value(1))
        .andExpect(jsonPath("$.content[0].targetId")
                .value(targetId));
    }

    @Test
    void testConflictingTargetFilters() throws Exception {

        mockMvc.perform(
                get(API + "/astronomical-targets")
                        .param("keyword", "M31")
                        .param("targetType", "GALAXY")
        )
        .andExpect(status().isBadRequest());
    }

    // ============================================
    // 4. Observation Station API
    // ============================================

    @Test
    void testObservationStationEndpoints() throws Exception {

        String name = "TEST-STATION-" + UUID.randomUUID();

        ObservationStationCreateRequest request =
                new ObservationStationCreateRequest(
                        name,
                        36.8151,
                        127.1139,
                        0.1
                );

        var result = mockMvc.perform(
                post(API + "/observation-stations")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isCreated())
        .andExpect(jsonPath("$.name").value(name))
        .andExpect(jsonPath("$.latitudeDeg").value(36.8151))
        .andReturn();

        String location =
                result.getResponse().getHeader("Location");

        org.junit.jupiter.api.Assertions.assertNotNull(location);

        mockMvc.perform(get(location))
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.name").value(name));

        mockMvc.perform(
                get(API + "/observation-stations")
                        .param("keyword", name)
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.totalElements").value(1));
    }

    // ============================================
    // 5. Analysis API
    // ============================================

    @Test
    void testCreateAndGetAstronomyJob() throws Exception {

        long orbitalId = createOrbit(createSatellite());

        AstronomyAnalysisRequest request =
                analysisRequest(List.of(orbitalId));

        var result = mockMvc.perform(
                post(API + "/analysis/jobs/astronomy")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isAccepted())
        .andExpect(jsonPath("$.status").value("PENDING"))
        .andExpect(jsonPath("$.analysisType")
                .value("ASTRONOMY_INTERFERENCE"))
        .andExpect(jsonPath("$.request.objective")
                .value("balanced"))
        .andReturn();

        String location =
                result.getResponse().getHeader("Location");

        org.junit.jupiter.api.Assertions.assertNotNull(location);

        mockMvc.perform(get(location))
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.status").value("PENDING"));

        mockMvc.perform(
                get(API + "/analysis/jobs")
                        .param("analysisType",
                                "ASTRONOMY_INTERFERENCE")
                        .param("status", "PENDING")
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.content").isArray());

        mockMvc.perform(get(location + "/result"))
        .andExpect(status().isNotFound());
    }

    @Test
    void testAnalysisWithMissingOrbitalElement() throws Exception {

        AstronomyAnalysisRequest request =
                analysisRequest(List.of(Long.MAX_VALUE));

        mockMvc.perform(
                post(API + "/analysis/jobs/astronomy")
                        .contentType(MediaType.APPLICATION_JSON)
                        .content(toJson(request))
        )
        .andExpect(status().isNotFound())
        .andExpect(jsonPath("$.status").value(404));
    }

    @Test
    void testGetCompletedAnalysisResult() throws Exception {

        long orbitalId = createOrbit(createSatellite());

        String jobId = analysisService
                .createAstronomyJob(
                        analysisRequest(List.of(orbitalId))
                )
                .id();

        AnalysisJob job = jobRepository
                .findById(jobId)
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

        jobRepository.flush();

        mockMvc.perform(
                get(
                        API + "/analysis/jobs/{id}/result",
                        jobId
                )
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.jobId").value(jobId))
        .andExpect(jsonPath("$.schemaVersion").value("1.0.0"))
        .andExpect(jsonPath(
                "$.result.comparison.geometricReductionPercentage"
        ).value(100));

        mockMvc.perform(
                get(API + "/analysis/results")
                        .param("analysisType",
                                "ASTRONOMY_INTERFERENCE")
        )
        .andExpect(status().isOk())
        .andExpect(jsonPath("$.content").isArray());
    }
}