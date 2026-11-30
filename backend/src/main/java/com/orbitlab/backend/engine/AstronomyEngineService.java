package com.orbitlab.backend.engine;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.ObservationStationResponse;
import com.orbitlab.backend.exception.EngineExecutionException;
import com.orbitlab.backend.exception.InvalidRequestException;
import com.orbitlab.backend.model.enums.OrbitFormat;

import jakarta.validation.ConstraintViolationException;
import jakarta.validation.Validator;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Service;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.util.HashSet;
import java.util.List;
import java.util.Objects;

@Service
public class AstronomyEngineService {

    private static final Logger logger =
            LoggerFactory.getLogger(
                    AstronomyEngineService.class
            );

    private final EngineProcessRunner processRunner;

    private final Validator validator;

    private final Path projectRoot;

    private final Path executable;

    private final Path workspaceRoot;

    private final Duration timeout;

    public AstronomyEngineService(
            EngineProcessRunner processRunner,
            Validator validator,

            @Value("${orbitlab.engine.project-root}")
            String projectRoot,

            @Value("${orbitlab.engine.executable}")
            String executable,

            @Value("${orbitlab.engine.workspace}")
            String workspace,

            @Value("${orbitlab.engine.timeout-seconds}")
            long timeoutSeconds
    ) {

        this.processRunner = processRunner;
        this.validator = validator;

        this.projectRoot = Path.of(projectRoot)
                .toAbsolutePath()
                .normalize();

        this.executable = resolvePath(
                Path.of(executable)
        );

        this.workspaceRoot = resolvePath(
                Path.of(workspace)
        );

        if (timeoutSeconds <= 0) {

            throw new IllegalArgumentException(
                    "Engine timeout must be positive."
            );
        }

        this.timeout = Duration.ofSeconds(
                timeoutSeconds
        );
    }

    // ============================================
    // Path Resolution
    // ============================================

    private Path resolvePath(Path path) {

        return projectRoot
                .resolve(path)
                .toAbsolutePath()
                .normalize();
    }

    public Path getExecutable() {
        return executable;
    }

    public Path getWorkspaceRoot() {
        return workspaceRoot;
    }

    // ============================================
    // Engine Availability
    // ============================================

    public boolean isAvailable() {

        return Files.isDirectory(projectRoot)
                && Files.isRegularFile(executable);
    }

    // ============================================
    // Input Validation
    // ============================================

    private void validateInput(
            AstronomyAnalysisRequest request,
            OrbitFormat format,
            List<Integer> indices,
            ObservationStationResponse station
    ) {

        if (request == null) {

            throw new InvalidRequestException(
                    "Analysis request is required."
            );
        }

        var violations = validator.validate(request);

        if (!violations.isEmpty()) {

            throw new ConstraintViolationException(
                    violations
            );
        }

        if (format == null) {

            throw new InvalidRequestException(
                    "Orbital format is required."
            );
        }

        if (indices == null || indices.isEmpty()) {

            throw new InvalidRequestException(
                    "Engine satellite indices are required."
            );
        }

        if (indices.stream().anyMatch(
                index -> index == null || index < 0
        )) {

            throw new InvalidRequestException(
                    "Engine indices must be non-negative."
            );
        }

        if (new HashSet<>(indices).size()
                != indices.size()) {

            throw new InvalidRequestException(
                    "Duplicate engine satellite indices."
            );
        }

        if (indices.size()
                != request.orbitalElementIds().size()) {

            throw new InvalidRequestException(
                    "Engine index count does not match "
                            + "orbital element count."
            );
        }

        if (station == null
                || !Objects.equals(
                        station.id(),
                        request.observationStationId()
                )) {

            throw new InvalidRequestException(
                    "Observation station does not match request."
            );
        }

        if (!Double.isFinite(station.latitudeDeg())
                || !Double.isFinite(station.longitudeDeg())
                || !Double.isFinite(station.altitudeKm())
                || station.latitudeDeg() < -90
                || station.latitudeDeg() > 90
                || station.longitudeDeg() < -180
                || station.longitudeDeg() > 180
                || station.altitudeKm() < -1
                || station.altitudeKm() > 100) {

            throw new InvalidRequestException(
                    "Invalid observation station coordinates."
            );
        }

        // Fractional UTC input support will be verified later.
        if (request.earliestStartUtc().getNano() != 0
                || request.latestEndUtc().getNano() != 0) {

            throw new InvalidRequestException(
                    "Engine integration currently requires "
                            + "whole-second UTC timestamps."
            );
        }
    }

    private Path requireInputFile(
            Path inputFile,
            String description
    ) {

        if (inputFile == null) {

            throw new InvalidRequestException(
                    description + " is required."
            );
        }

        Path resolved = resolvePath(inputFile);

        if (!Files.isRegularFile(resolved)
                || !Files.isReadable(resolved)) {

            throw new EngineExecutionException(
                    description + " not found: " + resolved
            );
        }

        return resolved;
    }

    // ============================================
    // Execute Astronomy Engine
    // ============================================

    public EngineExecutionResult execute(
            AstronomyAnalysisRequest request,
            OrbitFormat format,
            Path orbitFile,
            List<Integer> indices,
            Path targetCatalog,
            ObservationStationResponse station
    ) {

        validateInput(
                request,
                format,
                indices,
                station
        );

        if (!isAvailable()) {

            throw new EngineExecutionException(
                    "Native engine is unavailable: "
                            + executable
            );
        }

        Path resolvedOrbitFile = requireInputFile(
                orbitFile,
                "Orbital data file"
        );

        Path resolvedTargetCatalog = requireInputFile(
                targetCatalog,
                "Astronomical target catalog"
        );

        try {

            Files.createDirectories(workspaceRoot);

            Path workspace = Files.createTempDirectory(
                    workspaceRoot,
                    "run-"
            );

            String executionId =
                    workspace.getFileName().toString();

            Path outputDirectory =
                    workspace.resolve("output");

            Files.createDirectory(outputDirectory);

            Path logFile =
                    workspace.resolve("engine.log");

            Path reportFile =
                    outputDirectory.resolve(
                            "astronomy_report.json"
                    );

            List<String> command =
                    AstronomyCommandBuilder.build(
                            executable,
                            request,
                            format,
                            resolvedOrbitFile,
                            indices,
                            resolvedTargetCatalog,
                            station,
                            outputDirectory
                    );

            logger.info(
                    "Starting astronomy engine: {}",
                    executionId
            );

            EngineProcessRunner.ProcessResult processResult =
                    processRunner.run(
                            command,
                            projectRoot,
                            logFile,
                            timeout
                    );

            if (processResult.exitCode() != 0) {

                throw new EngineExecutionException(
                        "Astronomy engine exited with code "
                                + processResult.exitCode()
                                + ". Log: " + logFile
                );
            }

            if (!Files.isRegularFile(reportFile)
                    || Files.size(reportFile) == 0) {

                throw new EngineExecutionException(
                        "Engine did not produce a JSON report. "
                                + "Log: " + logFile
                );
            }

            logger.info(
                    "Astronomy engine completed: {}, "
                            + "elapsedMs={}, reportBytes={}",
                    executionId,
                    processResult.elapsedMilliseconds(),
                    Files.size(reportFile)
            );

            return new EngineExecutionResult(
                    executionId,
                    processResult.exitCode(),
                    workspace,
                    reportFile,
                    logFile,
                    processResult.elapsedMilliseconds(),
                    command
            );

        } catch (IOException exception) {

            throw new EngineExecutionException(
                    "Failed to prepare or verify engine files.",
                    exception
            );
        }
    }
}