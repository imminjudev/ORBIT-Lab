package com.orbitlab.backend;

import com.orbitlab.backend.dto.request.*;
import com.orbitlab.backend.dto.response.PageResponse;
import com.orbitlab.backend.model.enums.OrbitFormat;

import jakarta.validation.Validation;
import jakarta.validation.Validator;
import jakarta.validation.ValidatorFactory;

import org.junit.jupiter.api.AfterAll;
import org.junit.jupiter.api.BeforeAll;
import org.junit.jupiter.api.Test;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.PageImpl;
import org.springframework.data.domain.PageRequest;

import java.time.Instant;
import java.util.Arrays;
import java.util.List;

import static org.junit.jupiter.api.Assertions.*;

class DTOValidationTest {

    private static ValidatorFactory factory;

    private static Validator validator;

    private static final Instant BASE_TIME =
            Instant.parse("2026-11-26T10:49:05Z");

    @BeforeAll
    static void setUp() {

        factory = Validation
                .buildDefaultValidatorFactory();

        validator = factory.getValidator();
    }

    @AfterAll
    static void tearDown() {

        if (factory != null) {
            factory.close();
        }
    }

    private void assertValid(Object dto) {

        var violations = validator.validate(dto);

        assertTrue(
                violations.isEmpty(),
                violations.toString()
        );
    }

    private void assertInvalid(
            Object dto,
            String property
    ) {

        var violations = validator.validate(dto);

        assertTrue(
                violations.stream().anyMatch(
                        violation -> violation
                                .getPropertyPath()
                                .toString()
                                .equals(property)
                ),
                "Expected violation: " + property
                        + ", actual: " + violations
        );
    }

    private OrbitalElementCreateRequest createOrbit(
            double inclination,
            double eccentricity,
            double meanMotion
    ) {

        return new OrbitalElementCreateRequest(
                25544L,
                OrbitFormat.OMM,
                BASE_TIME,
                inclination,
                eccentricity,
                120.0,
                45.0,
                80.0,
                meanMotion,
                0.00001,
                "iss.csv",
                "TEST ORBIT DATA"
        );
    }

    private AstronomyAnalysisRequest createAnalysis(
            List<Long> orbitalElementIds,
            Instant latestEnd,
            double exposureSeconds,
            String fovShape,
            Double diameter,
            Double width,
            Double height
    ) {

        return new AstronomyAnalysisRequest(
                orbitalElementIds,
                "M31",
                1L,
                BASE_TIME,
                latestEnd,
                exposureSeconds,
                5.0,
                2,
                fovShape,
                diameter,
                width,
                height,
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
    // 1. Satellite Validation
    // ============================================

    @Test
    void testValidSatelliteRequest() {

        assertValid(
                new SatelliteCreateRequest(
                        25544L,
                        "ISS",
                        "1998-067A"
                )
        );
    }

    @Test
    void testInvalidSatelliteRequest() {

        SatelliteCreateRequest request =
                new SatelliteCreateRequest(
                        -1L,
                        " ",
                        null
                );

        assertInvalid(request, "noradId");

        assertInvalid(request, "name");
    }

    // ============================================
    // 2. Orbital Element Validation
    // ============================================

    @Test
    void testValidOrbitalElementRequest() {

        assertValid(
                createOrbit(
                        51.64,
                        0.0005,
                        15.49
                )
        );
    }

    @Test
    void testInvalidOrbitalParameters() {

        OrbitalElementCreateRequest request =
                createOrbit(
                        181.0,
                        1.0,
                        0.0
                );

        assertInvalid(
                request,
                "inclinationDeg"
        );

        assertInvalid(
                request,
                "eccentricity"
        );

        assertInvalid(
                request,
                "meanMotionRevPerDay"
        );
    }

    // ============================================
    // 3. Astronomical Target Validation
    // ============================================

    @Test
    void testValidAstronomicalTargetRequest() {

        assertValid(
                new AstronomicalTargetCreateRequest(
                        "M31",
                        "Andromeda Galaxy",
                        "GALAXY",
                        10.6847,
                        41.2690,
                        3.44
                )
        );
    }

    @Test
    void testInvalidCelestialCoordinates() {

        AstronomicalTargetCreateRequest request =
                new AstronomicalTargetCreateRequest(
                        "M31",
                        "Andromeda Galaxy",
                        "GALAXY",
                        360.0,
                        91.0,
                        3.44
                );

        assertInvalid(
                request,
                "rightAscensionDeg"
        );

        assertInvalid(
                request,
                "declinationDeg"
        );
    }

    // ============================================
    // 4. Observation Station Validation
    // ============================================

    @Test
    void testValidObservationStationRequest() {

        assertValid(
                new ObservationStationCreateRequest(
                        "Test Observatory",
                        36.8151,
                        127.1139,
                        0.1
                )
        );
    }

    @Test
    void testInvalidObservationStationCoordinates() {

        ObservationStationCreateRequest request =
                new ObservationStationCreateRequest(
                        "Invalid Station",
                        -91.0,
                        181.0,
                        -2.0
                );

        assertInvalid(request, "latitudeDeg");

        assertInvalid(request, "longitudeDeg");

        assertInvalid(request, "altitudeKm");
    }

    // ============================================
    // 5. Astronomy Analysis Validation
    // ============================================

    @Test
    void testValidCircularAnalysisRequest() {

        assertValid(
                createAnalysis(
                        List.of(1L, 2L),
                        BASE_TIME.plusSeconds(60),
                        20.0,
                        "circular",
                        60.0,
                        null,
                        null
                )
        );
    }

    @Test
    void testValidRectangularAnalysisRequest() {

        assertValid(
                createAnalysis(
                        List.of(1L, 2L),
                        BASE_TIME.plusSeconds(60),
                        20.0,
                        "rectangular",
                        null,
                        60.0,
                        30.0
                )
        );
    }

    @Test
    void testInvalidAnalysisTimeWindow() {

        AstronomyAnalysisRequest request =
                createAnalysis(
                        List.of(1L),
                        BASE_TIME.minusSeconds(60),
                        20.0,
                        "circular",
                        60.0,
                        null,
                        null
                );

        assertInvalid(
                request,
                "timeWindowValid"
        );

        AstronomyAnalysisRequest excessiveWindow =
                createAnalysis(
                        List.of(1L),
                        BASE_TIME.plusSeconds(8 * 86400L),
                        20.0,
                        "circular",
                        60.0,
                        null,
                        null
                );

        assertInvalid(
                excessiveWindow,
                "timeWindowValid"
        );
    }

    @Test
    void testSessionExceedsAnalysisWindow() {

        // 40 * 2 + 5 = 85 seconds
        // Available analysis window = 60 seconds

        AstronomyAnalysisRequest request =
                createAnalysis(
                        List.of(1L),
                        BASE_TIME.plusSeconds(60),
                        40.0,
                        "circular",
                        60.0,
                        null,
                        null
                );

        assertInvalid(
                request,
                "sessionDurationValid"
        );
    }

    @Test
    void testInvalidFovConfiguration() {

        AstronomyAnalysisRequest request =
                createAnalysis(
                        List.of(1L),
                        BASE_TIME.plusSeconds(60),
                        20.0,
                        "rectangular",
                        null,
                        60.0,
                        null
                );

        assertInvalid(
                request,
                "fovConfigurationValid"
        );
    }

    @Test
    void testDuplicateOrbitalElementIds() {

        AstronomyAnalysisRequest request =
                createAnalysis(
                        List.of(1L, 1L),
                        BASE_TIME.plusSeconds(60),
                        20.0,
                        "circular",
                        60.0,
                        null,
                        null
                );

        assertInvalid(
                request,
                "orbitalElementIdsUnique"
        );
    }

    @Test
    void testNullOrbitalElementId() {

        AstronomyAnalysisRequest request =
                createAnalysis(
                        Arrays.asList(1L, null),
                        BASE_TIME.plusSeconds(60),
                        20.0,
                        "circular",
                        60.0,
                        null,
                        null
                );

        var violations = validator.validate(request);

        assertTrue(
                violations.stream().anyMatch(
                        violation -> violation
                                .getPropertyPath()
                                .toString()
                                .startsWith("orbitalElementIds")
                )
        );
    }

    // ============================================
    // 6. Pagination Response
    // ============================================

    @Test
    void testPageResponseConversion() {

        Page<String> page = new PageImpl<>(
                List.of("ISS", "NOAA-14"),
                PageRequest.of(0, 2),
                5
        );

        PageResponse<String> response =
                PageResponse.from(page);

        assertEquals(
                List.of("ISS", "NOAA-14"),
                response.content()
        );

        assertEquals(0, response.page());

        assertEquals(2, response.size());

        assertEquals(5L, response.totalElements());

        assertEquals(3, response.totalPages());

        assertTrue(response.first());

        assertFalse(response.last());

        assertFalse(response.empty());
    }
}