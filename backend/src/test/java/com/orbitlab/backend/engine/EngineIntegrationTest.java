package com.orbitlab.backend.engine;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.ObservationStationResponse;
import com.orbitlab.backend.exception.EngineExecutionException;
import com.orbitlab.backend.exception.InvalidRequestException;
import com.orbitlab.backend.model.enums.OrbitFormat;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;

import tools.jackson.core.type.TypeReference;
import tools.jackson.databind.json.JsonMapper;

import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.time.Instant;
import java.util.List;
import java.util.Map;

import static org.junit.jupiter.api.Assertions.*;

@SpringBootTest
class EngineIntegrationTest {

    @Autowired
    private AstronomyEngineService engineService;

    @Autowired
    private EngineProcessRunner processRunner;

    @Autowired
    private JsonMapper jsonMapper;

    @TempDir
    Path tempDirectory;

    private static final Instant START_TIME =
            Instant.parse("2026-11-26T10:49:05Z");

    private static final Instant END_TIME =
            Instant.parse("2026-11-26T10:50:05Z");

    private static final Path ORBIT_FILE =
            Path.of("data/samples/iss.csv");

    private static final Path TARGET_CATALOG =
            Path.of(
                    "data/samples/astronomical_targets.csv"
            );

    // ============================================
    // Helper Methods
    // ============================================

    private ObservationStationResponse station() {

        return new ObservationStationResponse(
                1L,
                "TEST OBSERVATION STATION",
                36.8151,
                127.1139,
                0.0,
                START_TIME
        );
    }

    private AstronomyAnalysisRequest request(
            String targetId,
            List<Long> orbitalIds,
            String shape,
            Double diameter,
            Double width,
            Double height
    ) {

        return new AstronomyAnalysisRequest(
                orbitalIds,
                targetId,
                1L,
                START_TIME,
                END_TIME,
                20.0,
                0.0,
                1,
                shape,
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

    private AstronomyAnalysisRequest circularRequest() {

        return request(
                "M31",
                List.of(1L),
                "circular",
                3600.0,
                null,
                null
        );
    }

    private EngineExecutionResult executeSample() {

        return engineService.execute(
                circularRequest(),
                OrbitFormat.OMM,
                ORBIT_FILE,
                List.of(0),
                TARGET_CATALOG,
                station()
        );
    }

    // ============================================
    // 1. Engine Availability
    // ============================================

    @Test
    void testEngineAvailability() {

        assertTrue(
                engineService.isAvailable(),
                "Engine executable not found: "
                        + engineService.getExecutable()
        );

        assertTrue(
                Files.isRegularFile(
                        engineService.getExecutable()
                )
        );
    }

    // ============================================
    // 2. Circular FOV Command
    // ============================================

    @Test
    void testCircularCommandBuilder() {

        List<String> command =
                AstronomyCommandBuilder.build(
                        Path.of("engine.exe"),
                        circularRequest(),
                        OrbitFormat.OMM,
                        ORBIT_FILE,
                        List.of(0),
                        TARGET_CATALOG,
                        station(),
                        Path.of("output")
                );

        assertEquals(30, command.size());

        assertEquals("omm", command.get(1));

        assertEquals("0", command.get(3));

        assertEquals("M31", command.get(5));

        assertEquals(
                START_TIME.toString(),
                command.get(6)
        );

        assertEquals(
                END_TIME.toString(),
                command.get(7)
        );

        assertEquals("balanced", command.get(16));

        assertEquals("exhaustive", command.get(17));

        assertEquals("json", command.get(18));

        assertEquals("circular", command.get(20));

        // 3600 arcmin = 60 degrees
        assertEquals("60.0", command.get(21));

        assertEquals("5.0", command.get(22));

        assertEquals("1", command.get(27));

        assertEquals("10000", command.get(29));
    }

    // ============================================
    // 3. Rectangular FOV Command
    // ============================================

    @Test
    void testRectangularCommandBuilder() {

        AstronomyAnalysisRequest request = request(
                "M31",
                List.of(1L, 2L, 3L),
                "rectangular",
                null,
                120.0,
                60.0
        );

        List<String> command =
                AstronomyCommandBuilder.build(
                        Path.of("engine.exe"),
                        request,
                        OrbitFormat.TLE,
                        Path.of("satellites.tle"),
                        List.of(0, 1, 2),
                        TARGET_CATALOG,
                        station(),
                        Path.of("output")
                );

        assertEquals(31, command.size());

        assertEquals("tle", command.get(1));

        assertEquals("0,1,2", command.get(3));

        assertEquals(
                "rectangular",
                command.get(20)
        );

        // 120 arcmin = 2 degrees
        assertEquals("2.0", command.get(21));

        // 60 arcmin = 1 degree
        assertEquals("1.0", command.get(22));

        assertEquals("5.0", command.get(23));

        assertEquals("10000", command.get(30));
    }

    // ============================================
    // 4. Actual C++ Engine Execution
    // ============================================

    @Test
    void testExecuteAstronomyEngine() throws Exception {

        EngineExecutionResult result =
                executeSample();

        assertEquals(0, result.exitCode());

        assertNotNull(result.executionId());

        assertTrue(
                result.elapsedMilliseconds() >= 0
        );

        assertTrue(
                Files.isDirectory(result.workspace())
        );

        assertTrue(
                Files.isRegularFile(result.reportFile())
        );

        assertTrue(
                Files.size(result.reportFile()) > 0
        );

        assertTrue(
                Files.isRegularFile(result.logFile())
        );

        String json = Files.readString(
                result.reportFile()
        );

        Map<String, Object> report =
                jsonMapper.readValue(
                        json,
                        new TypeReference<Map<String, Object>>() {}
                );

        assertEquals(
                "1.0.0",
                report.get("schemaVersion")
        );

        assertInstanceOf(
                Map.class,
                report.get("target")
        );

        Map<?, ?> target =
                (Map<?, ?>) report.get("target");

        assertEquals("M31", target.get("id"));

        assertInstanceOf(
                Map.class,
                report.get("comparison")
        );

        Map<?, ?> comparison =
                (Map<?, ?>) report.get("comparison");

        assertInstanceOf(
                Number.class,
                comparison.get(
                        "geometricReductionPercentage"
                )
        );

        Number reduction = (Number) comparison.get(
                "geometricReductionPercentage"
        );

        // Compare against the Step 38 reference result.
        assertEquals(
                100.0,
                reduction.doubleValue(),
                0.000001
        );

        System.out.println(
                "[ENGINE] Exit code: "
                        + result.exitCode()
        );

        System.out.println(
                "[ENGINE] Process time: "
                        + result.elapsedMilliseconds()
                        + " ms"
        );

        System.out.println(
                "[ENGINE] Report: "
                        + result.reportFile()
        );

        System.out.println(
                "[ENGINE] Geometric reduction: "
                        + reduction + "%"
        );
    }

    // ============================================
    // 5. Workspace Isolation
    // ============================================

    @Test
    void testUniqueExecutionWorkspace() {

        EngineExecutionResult first =
                executeSample();

        EngineExecutionResult second =
                executeSample();

        assertNotEquals(
                first.executionId(),
                second.executionId()
        );

        assertNotEquals(
                first.workspace(),
                second.workspace()
        );

        assertNotEquals(
                first.reportFile(),
                second.reportFile()
        );

        assertTrue(
                Files.isRegularFile(
                        first.reportFile()
                )
        );

        assertTrue(
                Files.isRegularFile(
                        second.reportFile()
                )
        );
    }

    // ============================================
    // 6. Invalid Satellite Indices
    // ============================================

    @Test
    void testDuplicateSatelliteIndices() {

        AstronomyAnalysisRequest request =
                request(
                        "M31",
                        List.of(1L, 2L),
                        "circular",
                        3600.0,
                        null,
                        null
                );

        assertThrows(
                InvalidRequestException.class,
                () -> engineService.execute(
                        request,
                        OrbitFormat.OMM,
                        ORBIT_FILE,
                        List.of(0, 0),
                        TARGET_CATALOG,
                        station()
                )
        );
    }

    // ============================================
    // 7. Missing Input File
    // ============================================

    @Test
    void testMissingOrbitalInputFile() {

        Path missingFile =
                tempDirectory.resolve("missing.csv");

        EngineExecutionException exception =
                assertThrows(
                        EngineExecutionException.class,
                        () -> engineService.execute(
                                circularRequest(),
                                OrbitFormat.OMM,
                                missingFile,
                                List.of(0),
                                TARGET_CATALOG,
                                station()
                        )
                );

        assertTrue(
                exception.getMessage().contains(
                        "Orbital data file not found"
                )
        );
    }

    // ============================================
    // 8. Native Process Failure
    // ============================================

    @Test
    void testEngineNonZeroExitCode() {

        AstronomyAnalysisRequest request =
                request(
                        "NONEXISTENT-TARGET-999999",
                        List.of(1L),
                        "circular",
                        3600.0,
                        null,
                        null
                );

        EngineExecutionException exception =
                assertThrows(
                        EngineExecutionException.class,
                        () -> engineService.execute(
                                request,
                                OrbitFormat.OMM,
                                ORBIT_FILE,
                                List.of(0),
                                TARGET_CATALOG,
                                station()
                        )
                );

        assertTrue(
                exception.getMessage().contains(
                        "exited with code"
                )
        );
    }

    // ============================================
    // 9. Process Timeout
    // ============================================

    @Test
    void testProcessTimeout() throws Exception {

        Path sourceFile =
                tempDirectory.resolve(
                        "SleepProcess.java"
                );

        Files.writeString(
                sourceFile,
                """
                public class SleepProcess {

                    public static void main(
                            String[] args
                    ) throws Exception {

                        Thread.sleep(30000);
                    }
                }
                """
        );

        Path javaExecutable = Path.of(
                System.getProperty("java.home"),
                "bin",
                "java.exe"
        );

        if (!Files.isRegularFile(javaExecutable)) {

            javaExecutable = Path.of(
                    System.getProperty("java.home"),
                    "bin",
                    "java"
            );
        }

        List<String> command = List.of(
                javaExecutable.toString(),
                sourceFile.toString()
        );

        Path logFile =
                tempDirectory.resolve("timeout.log");

        EngineExecutionException exception =
                assertThrows(
                        EngineExecutionException.class,
                        () -> processRunner.run(
                                command,
                                tempDirectory,
                                logFile,
                                Duration.ofMillis(300)
                        )
                );

        assertTrue(
                exception.getMessage().contains(
                        "timed out"
                )
        );
    }
}