package com.orbitlab.backend.engine;

import com.orbitlab.backend.dto.response.OrbitalElementResponse;
import com.orbitlab.backend.dto.response.TrajectoryResponse;
import com.orbitlab.backend.engine.input.EngineInputPreparer;
import com.orbitlab.backend.exception.EngineExecutionException;
import com.orbitlab.backend.exception.InvalidRequestException;
import com.orbitlab.backend.model.enums.OrbitFormat;

import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Service;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.time.Instant;
import java.time.format.DateTimeParseException;
import java.util.List;
import java.util.Locale;
import java.util.Objects;
import java.util.concurrent.Semaphore;


@Service
public class TrajectoryEngineService {

    private static final Logger logger =
            LoggerFactory.getLogger(
                    TrajectoryEngineService.class
            );

    private static final int MAX_SAMPLES = 10000;

    private static final int MAX_DURATION_SECONDS = 86400;

    private static final long MAX_OUTPUT_BYTES =
            5L * 1024L * 1024L;

    private static final Duration MAX_EPOCH_DISTANCE =
            Duration.ofDays(30);

    private static final Duration TIMEOUT =
            Duration.ofSeconds(5);

    private static final Instant MIN_TIME =
            Instant.parse("1900-01-01T00:00:00Z");

    private static final Instant MAX_TIME =
            Instant.parse("2100-12-31T23:59:59Z");


    private final EngineInputPreparer inputPreparer;

    private final EngineProcessRunner processRunner;

    private final JsonMapper jsonMapper;

    private final Path projectRoot;

    private final Path executable;

    private final Path workspaceRoot;

    private final Semaphore permits =
            new Semaphore(2);


    public TrajectoryEngineService(

            EngineInputPreparer inputPreparer,

            EngineProcessRunner processRunner,

            JsonMapper jsonMapper,

            AstronomyEngineService astronomyEngineService,

            @Value("${orbitlab.engine.project-root}")
            String projectRoot,

            @Value("${orbitlab.engine.trajectory-executable:"
                    + "engine/build/Release/trajectory_engine.exe}")
            String executable

    ) {

        this.inputPreparer = inputPreparer;

        this.processRunner = processRunner;

        this.jsonMapper = jsonMapper;

        this.projectRoot = Path.of(projectRoot)
                .toAbsolutePath()
                .normalize();

        this.executable = this.projectRoot
                .resolve(executable)
                .normalize();

        this.workspaceRoot = astronomyEngineService
                .getWorkspaceRoot();

    }


    // ============================================
    // Native Output Structure
    // ============================================

    public record NativeTrajectory(

            Long noradId,

            String epochUtc,

            List<TrajectoryResponse.Sample> samples

    ) {
    }


    // ============================================
    // Input Validation
    // ============================================

    private Instant validateRequest(

            Long orbitalElementId,

            String startUtc,

            int durationSeconds,

            int stepSeconds

    ) {

        if (orbitalElementId == null
                || orbitalElementId <= 0) {

            throw new InvalidRequestException(
                    "Invalid orbital element ID."
            );
        }

        if (durationSeconds < 1
                || durationSeconds > MAX_DURATION_SECONDS
                || stepSeconds < 1
                || stepSeconds > 60
                || stepSeconds > durationSeconds) {

            throw new InvalidRequestException(
                    "Invalid trajectory sampling configuration."
            );
        }

        int count =
                (durationSeconds + stepSeconds - 1)
                / stepSeconds + 1;

        if (count > MAX_SAMPLES) {

            throw new InvalidRequestException(
                    "Trajectory sample limit exceeded."
            );
        }

        if (startUtc == null
                || !startUtc.matches(
                        "\\d{4}-\\d{2}-\\d{2}T"
                        + "\\d{2}:\\d{2}:\\d{2}Z"
                )) {

            throw new InvalidRequestException(
                    "Whole-second UTC timestamp is required."
            );
        }

        try {

            Instant start = Instant.parse(startUtc);

            Instant end = start.plusSeconds(durationSeconds);

            if (!start.toString().equals(startUtc)
                    || start.isBefore(MIN_TIME)
                    || end.isAfter(MAX_TIME)) {

                throw new InvalidRequestException(
                        "Unsupported trajectory time range."
                );
            }

            return start;

        } catch (DateTimeParseException exception) {

            throw new InvalidRequestException(
                    "Invalid UTC timestamp."
            );
        }
    }


    private void validateEpochDistance(

            Instant start,

            Instant end,

            Instant epoch

    ) {

        if (start.isBefore(epoch.minus(MAX_EPOCH_DISTANCE))
                || end.isAfter(epoch.plus(MAX_EPOCH_DISTANCE))) {

            throw new InvalidRequestException(
                    "Trajectory must remain within 30 days of epoch."
            );
        }

    }


    // ============================================
    // Generate Trajectory
    // ============================================

    public TrajectoryResponse generate(

            Long orbitalElementId,

            String startUtc,

            int durationSeconds,

            int stepSeconds

    ) {

        Instant start = validateRequest(

                orbitalElementId,

                startUtc,

                durationSeconds,

                stepSeconds

        );

        Instant end =
                start.plusSeconds(durationSeconds);

        if (!permits.tryAcquire()) {

            throw new InvalidRequestException(
                    "Trajectory engine is busy."
            );
        }

        try {

            var input = inputPreparer.prepareTrajectory(
                    orbitalElementId
            );

            OrbitalElementResponse element =
                    input.element();

            validateEpochDistance(
                    start,
                    end,
                    element.epochUtc()
            );

            if (!Files.isRegularFile(executable)) {

                throw new EngineExecutionException(
                        "Trajectory executable is unavailable."
                );
            }

            Files.createDirectories(workspaceRoot);

            Path workspace =
                    Files.createTempDirectory(
                            workspaceRoot,
                            "trajectory-"
                    );

            String format = element.orbitFormat()
                    .name()
                    .toLowerCase(Locale.ROOT);

            Path inputFile = workspace.resolve(

                    element.orbitFormat() == OrbitFormat.OMM
                            ? "satellite.csv"
                            : "satellite.tle"

            );

            Path outputFile =
                    workspace.resolve("trajectory.json");

            Path logFile =
                    workspace.resolve("engine.log");

            Files.writeString(

                    inputFile,

                    input.orbitalData(),

                    StandardCharsets.UTF_8

            );

            List<String> command = List.of(

                    executable.toString(),

                    format,

                    inputFile.toString(),

                    start.toString(),

                    Integer.toString(durationSeconds),

                    Integer.toString(stepSeconds),

                    outputFile.toString()

            );

            logger.info(

                    "Generating trajectory: orbitalElementId={}",

                    orbitalElementId

            );

            EngineProcessRunner.ProcessResult process =
                    processRunner.run(

                            command,

                            projectRoot,

                            logFile,

                            TIMEOUT

                    );

            if (process.exitCode() != 0) {

                throw new EngineExecutionException(
                        "Trajectory engine failed. Log: " + logFile
                );
            }

            if (!Files.isRegularFile(outputFile)
                    || Files.size(outputFile) == 0
                    || Files.size(outputFile) > MAX_OUTPUT_BYTES) {

                throw new EngineExecutionException(
                        "Invalid trajectory output file."
                );
            }

            NativeTrajectory nativeData;

            try {

                nativeData = jsonMapper.readValue(

                        Files.readString(
                                outputFile,
                                StandardCharsets.UTF_8
                        ),

                        NativeTrajectory.class

                );

            } catch (RuntimeException exception) {

                throw new EngineExecutionException(
                        "Invalid trajectory JSON output.",
                        exception
                );
            }

            validateNativeOutput(

                    nativeData,

                    element,

                    start,

                    durationSeconds,

                    stepSeconds

            );

            logger.info(

                    "Trajectory completed: samples={}, elapsedMs={}",

                    nativeData.samples().size(),

                    process.elapsedMilliseconds()

            );

            return new TrajectoryResponse(

                    "1.0.0",

                    element.id(),

                    element.satelliteName(),

                    element.noradId(),

                    "ECEF",

                    "km",

                    "ORBIT-Lab C++ SGP4 / approximate GMST transform",

                    nativeData.epochUtc(),

                    start.toString(),

                    end.toString(),

                    stepSeconds,

                    process.elapsedMilliseconds(),

                    nativeData.samples()

            );

        } catch (IOException exception) {

            throw new EngineExecutionException(
                    "Failed to prepare trajectory engine files.",
                    exception
            );

        } finally {

            permits.release();

        }
    }


    // ============================================
    // Validate Native Output
    // ============================================

    private void validateNativeOutput(

            NativeTrajectory data,

            OrbitalElementResponse element,

            Instant start,

            int durationSeconds,

            int stepSeconds

    ) {

        int expectedCount =
                (durationSeconds + stepSeconds - 1)
                / stepSeconds + 1;

        if (data == null
                || !Objects.equals(
                        data.noradId(),
                        element.noradId()
                )
                || data.epochUtc() == null
                || data.samples() == null
                || data.samples().size() != expectedCount) {

            throw new EngineExecutionException(
                    "Trajectory metadata mismatch."
            );
        }

        Instant nativeEpoch;

        try {

            nativeEpoch =
                    Instant.parse(data.epochUtc());

        } catch (DateTimeParseException exception) {

            throw new EngineExecutionException(
                    "Invalid native orbital epoch.",
                    exception
            );
        }

        Duration tolerance =
                element.orbitFormat() == OrbitFormat.OMM

                        ? Duration.ofNanos(1000)

                        : Duration.ofMillis(1);

        if (Duration.between(
                nativeEpoch,
                element.epochUtc()
        ).abs().compareTo(tolerance) > 0) {

            throw new EngineExecutionException(
                    "Native orbital epoch mismatch."
            );
        }

        for (int i = 0; i < expectedCount; i++) {

            var sample = data.samples().get(i);

            String expectedTime = start.plusSeconds(

                    Math.min(
                            (long) i * stepSeconds,
                            durationSeconds
                    )

            ).toString();

            if (sample == null
                    || !expectedTime.equals(sample.timestampUtc())
                    || !validCoordinate(sample.xKm())
                    || !validCoordinate(sample.yKm())
                    || !validCoordinate(sample.zKm())) {

                throw new EngineExecutionException(
                        "Invalid trajectory sample."
                );
            }

            double radius = Math.hypot(

                    Math.hypot(sample.xKm(), sample.yKm()),

                    sample.zKm()

            );

            if (radius < 1.0) {

                throw new EngineExecutionException(
                        "Invalid geocentric distance."
                );
            }
        }
    }


    private boolean validCoordinate(Double value) {

        return value != null
                && Double.isFinite(value)
                && Math.abs(value) <= 1e9;

    }

}