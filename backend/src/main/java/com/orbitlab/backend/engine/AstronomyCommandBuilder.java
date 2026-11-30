package com.orbitlab.backend.engine;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.ObservationStationResponse;
import com.orbitlab.backend.model.enums.OrbitFormat;

import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.stream.Collectors;

public final class AstronomyCommandBuilder {

    private AstronomyCommandBuilder() {
    }

    private static String number(double value) {

        if (!Double.isFinite(value)) {
            throw new IllegalArgumentException(
                    "Engine arguments must be finite."
            );
        }

        return Double.toString(value);
    }

    private static String arcminToDegrees(double arcmin) {

        return number(arcmin / 60.0);
    }

    public static List<String> build(
            Path executable,
            AstronomyAnalysisRequest request,
            OrbitFormat format,
            Path orbitFile,
            List<Integer> indices,
            Path targetCatalog,
            ObservationStationResponse station,
            Path outputDirectory
    ) {

        List<String> command = new ArrayList<>();

        // Executable
        command.add(executable.toString());

        // Orbital data
        command.add(
                format.name().toLowerCase(Locale.ROOT)
        );

        command.add(orbitFile.toString());

        command.add(
                indices.stream()
                        .map(String::valueOf)
                        .collect(Collectors.joining(","))
        );

        // Astronomical target
        command.add(targetCatalog.toString());
        command.add(request.targetId());

        // Observation time window
        command.add(
                request.earliestStartUtc().toString()
        );

        command.add(
                request.latestEndUtc().toString()
        );

        // Exposure configuration
        command.add(number(request.exposureSeconds()));
        command.add(number(request.gapSeconds()));
        command.add(request.exposureCount().toString());

        // Observation station
        command.add(number(station.latitudeDeg()));
        command.add(number(station.longitudeDeg()));
        command.add(number(station.altitudeKm()));

        // Photometric properties
        command.add(number(request.satelliteAreaM2()));
        command.add(number(request.reflectance()));

        // Optimization configuration
        command.add(request.objective());
        command.add(request.strategy());

        // Output configuration
        command.add("json");
        command.add(outputDirectory.toString());

        // Telescope field of view
        command.add(request.fovShape());

        switch (request.fovShape()) {

            case "circular" ->

                    command.add(
                            arcminToDegrees(
                                    request.diameterArcmin()
                            )
                    );

            case "rectangular" -> {

                command.add(
                        arcminToDegrees(
                                request.widthArcmin()
                        )
                );

                command.add(
                        arcminToDegrees(
                                request.heightArcmin()
                        )
                );
            }

            default -> throw new IllegalArgumentException(
                    "Unsupported FOV shape: "
                            + request.fovShape()
            );
        }

        // Optional engine arguments
        command.add(number(request.searchStepSeconds()));

        command.add(number(request.visibilityStepSeconds()));

        command.add(number(request.crossingStepSeconds()));

        command.add(number(request.brightnessStepSeconds()));

        command.add(number(request.positionAngleDeg()));

        command.add(
                request.requireDarkSky() ? "1" : "0"
        );

        command.add(number(request.limitingMagnitude()));

        command.add(request.maxCandidates().toString());

        return List.copyOf(command);
    }
}