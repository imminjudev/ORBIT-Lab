package com.orbitlab.backend.engine.input;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.engine.AstronomyEngineService;
import com.orbitlab.backend.exception.*;
import com.orbitlab.backend.mapper.EntityMapper;
import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.OrbitFormat;
import com.orbitlab.backend.repository.*;

import jakarta.validation.ConstraintViolationException;
import jakarta.validation.Validator;

import org.springframework.stereotype.Component;
import org.springframework.transaction.annotation.Transactional;

import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.time.LocalDateTime;
import java.util.*;
import java.util.stream.IntStream;

@Component
public class EngineInputPreparer {

    private static final String OMM_HEADER =
            "OBJECT_NAME,OBJECT_ID,EPOCH,MEAN_MOTION,"
            + "ECCENTRICITY,INCLINATION,RA_OF_ASC_NODE,"
            + "ARG_OF_PERICENTER,MEAN_ANOMALY,EPHEMERIS_TYPE,"
            + "CLASSIFICATION_TYPE,NORAD_CAT_ID,ELEMENT_SET_NO,"
            + "REV_AT_EPOCH,BSTAR,MEAN_MOTION_DOT,MEAN_MOTION_DDOT";

    private static final String TARGET_HEADER =
            "id,name,type,frame,ra_deg,dec_deg";

    private static final Set<String> TARGET_TYPES = Set.of(
            "STAR",
            "GALAXY",
            "NEBULA",
            "OPEN_CLUSTER",
            "GLOBULAR_CLUSTER",
            "OTHER"
    );

    private final OrbitalElementRepository orbitalRepository;
    private final AstronomicalTargetRepository targetRepository;
    private final ObservationStationRepository stationRepository;

    private final AstronomyEngineService engineService;
    private final EntityMapper mapper;
    private final JsonMapper jsonMapper;
    private final Validator validator;

    public EngineInputPreparer(
            OrbitalElementRepository orbitalRepository,
            AstronomicalTargetRepository targetRepository,
            ObservationStationRepository stationRepository,
            AstronomyEngineService engineService,
            EntityMapper mapper,
            JsonMapper jsonMapper,
            Validator validator
    ) {
        this.orbitalRepository = orbitalRepository;
        this.targetRepository = targetRepository;
        this.stationRepository = stationRepository;
        this.engineService = engineService;
        this.mapper = mapper;
        this.jsonMapper = jsonMapper;
        this.validator = validator;
    }

    @Transactional(readOnly = true)
    public PreparedEngineInput prepare(String requestJson) {

        AstronomyAnalysisRequest request =
                jsonMapper.readValue(
                        requestJson,
                        AstronomyAnalysisRequest.class
                );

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

        AstronomicalTarget target = targetRepository
                .findById(request.targetId())
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Astronomical target not found."
                        )
                );

        if (!target.getTargetId().equals(request.targetId())) {
            throw new InvalidRequestException(
                    "Target ID must match the stored target ID."
            );
        }

        ObservationStation station = stationRepository
                .findById(request.observationStationId())
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Observation station not found."
                        )
                );

        List<OrbitalElement> elements = new ArrayList<>();

        Set<Long> satelliteIds = new HashSet<>();

        OrbitFormat format = null;

        // Preserve the requested orbital element order.
        for (Long id : request.orbitalElementIds()) {

            OrbitalElement element = orbitalRepository
                    .findById(id)
                    .orElseThrow(() ->
                            new ResourceNotFoundException(
                                    "Orbital element not found: " + id
                            )
                    );

            if (!satelliteIds.add(
                    element.getSatellite().getNoradId()
            )) {
                throw new InvalidRequestException(
                        "Duplicate satellite in analysis request."
                );
            }

            if (format == null) {
                format = element.getOrbitFormat();
            }

            if (format != element.getOrbitFormat()) {
                throw new InvalidRequestException(
                        "Mixed orbital formats are not supported."
                );
            }

            elements.add(element);
        }

        String orbitalData = switch (format) {
            case OMM -> buildOmmData(elements);
            case TLE -> buildTleData(elements);
        };

        String targetData = buildTargetData(target);

        try {

            Files.createDirectories(
                    engineService.getWorkspaceRoot()
            );

            Path inputDirectory =
                    Files.createTempDirectory(
                            engineService.getWorkspaceRoot(),
                            "input-"
                    );

            String orbitFileName =
                    format == OrbitFormat.OMM
                            ? "satellites.csv"
                            : "satellites.tle";

            Path orbitFile =
                    inputDirectory.resolve(orbitFileName);

            Path targetCatalog =
                    inputDirectory.resolve("targets.csv");

            Files.writeString(
                    orbitFile,
                    orbitalData,
                    StandardCharsets.UTF_8
            );

            Files.writeString(
                    targetCatalog,
                    targetData,
                    StandardCharsets.UTF_8
            );

            List<Integer> indices = IntStream
                    .range(0, elements.size())
                    .boxed()
                    .toList();

            return new PreparedEngineInput(
                    request,
                    format,
                    inputDirectory,
                    orbitFile,
                    indices,
                    targetCatalog,
                    mapper.toResponse(station),
                    satelliteIds
            );

        } catch (IOException exception) {

            throw new EngineExecutionException(
                    "Failed to generate engine input files.",
                    exception
            );
        }
    }

    // ============================================
    // OMM CSV Generation
    // ============================================

    private String buildOmmData(
            List<OrbitalElement> elements
    ) {

        StringBuilder csv = new StringBuilder();

        csv.append(OMM_HEADER).append('\n');

        for (OrbitalElement element : elements) {

            List<String> lines = element.getRawData()
                    .strip()
                    .lines()
                    .toList();

            String row;

            if (lines.size() == 1) {

                row = lines.get(0);

            } else if (lines.size() == 2
                    && OMM_HEADER.equals(lines.get(0))) {

                row = lines.get(1);

            } else {

                throw new InvalidRequestException(
                        "Expected one complete OMM CSV record."
                );
            }

            if (row.contains("\"")
                    || row.chars().anyMatch(Character::isISOControl)) {

                throw new InvalidRequestException(
                        "Unsupported OMM CSV field format."
                );
            }

            String[] fields = row.split(",", -1);

            if (fields.length != 17) {

                throw new InvalidRequestException(
                        "OMM record must contain 17 fields."
                );
            }

            validateOmmRecord(fields, element);

            // Preserve all original orbital fields.
            csv.append(row).append('\n');
        }

        return csv.toString();
    }

    private void validateOmmRecord(
            String[] fields,
            OrbitalElement element
    ) {

        try {

            long noradId = Long.parseLong(
                    fields[11].strip()
            );

            if (noradId
                    != element.getSatellite().getNoradId()) {

                throw new InvalidRequestException(
                        "OMM NORAD ID mismatch."
                );
            }

            String epochText = fields[2].strip();

            if (epochText.endsWith("Z")) {

                epochText = epochText.substring(
                        0,
                        epochText.length() - 1
                );
            }

            LocalDateTime rawEpoch =
                    LocalDateTime.parse(epochText);

            Duration difference = Duration.between(
                    element.getEpochUtc(),
                    rawEpoch
            ).abs();

            if (difference.compareTo(
                    Duration.ofNanos(1000)
            ) > 0) {

                throw new InvalidRequestException(
                        "OMM epoch mismatch."
                );
            }

            requireMatchingNumber(
                    fields[3],
                    element.getMeanMotionRevPerDay()
            );

            requireMatchingNumber(
                    fields[4],
                    element.getEccentricity()
            );

            requireMatchingNumber(
                    fields[5],
                    element.getInclinationDeg()
            );

            requireMatchingNumber(
                    fields[6],
                    element.getRaanDeg()
            );

            requireMatchingNumber(
                    fields[7],
                    element.getArgumentOfPerigeeDeg()
            );

            requireMatchingNumber(
                    fields[8],
                    element.getMeanAnomalyDeg()
            );

            if (element.getBstar() != null) {

                requireMatchingNumber(
                        fields[14],
                        element.getBstar()
                );
            }

            // Do not fabricate derivative values.
            if (!Double.isFinite(
                    Double.parseDouble(fields[15])
            ) || !Double.isFinite(
                    Double.parseDouble(fields[16])
            )) {

                throw new InvalidRequestException(
                        "Invalid OMM mean motion derivatives."
                );
            }

        } catch (NumberFormatException
                 | java.time.format.DateTimeParseException exception) {

            throw new InvalidRequestException(
                    "Invalid OMM orbital data."
            );
        }
    }

    private void requireMatchingNumber(
            String raw,
            double stored
    ) {

        double parsed = Double.parseDouble(raw.strip());

        if (!Double.isFinite(parsed)
                || !Double.isFinite(stored)
                || parsed != stored) {

            throw new InvalidRequestException(
                    "Raw OMM values do not match stored orbital values."
            );
        }
    }

    // ============================================
    // TLE Generation
    // ============================================

    private String buildTleData(
            List<OrbitalElement> elements
    ) {

        StringBuilder tle = new StringBuilder();

        for (OrbitalElement element : elements) {

            List<String> lines =
                    element.getRawData().lines().toList();

            String line1;
            String line2;

            if (lines.size() == 2) {

                line1 = lines.get(0);
                line2 = lines.get(1);

            } else if (lines.size() == 3) {

                line1 = lines.get(1);
                line2 = lines.get(2);

            } else {

                throw new InvalidRequestException(
                        "Expected two TLE lines with optional name."
                );
            }

            if (line1.length() != 69
                    || line2.length() != 69
                    || !line1.startsWith("1 ")
                    || !line2.startsWith("2 ")
                    || !line1.matches("[ -~]{69}")
                    || !line2.matches("[ -~]{69}")) {

                throw new InvalidRequestException(
                        "Invalid TLE line structure."
                );
            }

            try {

                long id1 = Long.parseLong(
                        line1.substring(2, 7).strip()
                );

                long id2 = Long.parseLong(
                        line2.substring(2, 7).strip()
                );

                long expected =
                        element.getSatellite().getNoradId();

                if (id1 != expected || id2 != expected) {

                    throw new InvalidRequestException(
                            "TLE NORAD ID mismatch."
                    );
                }

            } catch (NumberFormatException exception) {

                throw new InvalidRequestException(
                        "Invalid TLE satellite identifier."
                );
            }

            String name = element.getSatellite().getName();

            if (name.isBlank()
                    || name.chars().anyMatch(
                            Character::isISOControl
                    )) {

                throw new InvalidRequestException(
                        "Invalid TLE satellite name."
                );
            }

            tle.append(name).append('\n');

            tle.append(line1).append('\n');

            tle.append(line2).append('\n');
        }

        return tle.toString();
    }

    // ============================================
    // Astronomical Target CSV
    // ============================================

    private String buildTargetData(
            AstronomicalTarget target
    ) {

        String type = target.getTargetType();

        if (type == null || type.isBlank()) {

            type = "OTHER";

        } else {

            type = type.strip().toUpperCase(Locale.ROOT);
        }

        if (!TARGET_TYPES.contains(type)) {

            throw new InvalidRequestException(
                    "Unsupported astronomical target type."
            );
        }

        return TARGET_HEADER + "\n"
                + csvCell(target.getTargetId()) + ","
                + csvCell(target.getName()) + ","
                + type + ","
                + "ICRS,"
                + Double.toString(
                        target.getRightAscensionDeg()
                ) + ","
                + Double.toString(
                        target.getDeclinationDeg()
                ) + "\n";
    }

    private String csvCell(String value) {

        if (value == null
                || value.isBlank()
                || value.contains(",")
                || value.contains("\"")
                || value.chars().anyMatch(
                        Character::isISOControl
                )) {

            throw new InvalidRequestException(
                    "Unsupported CSV text value."
            );
        }

        return value;
    }

    // ============================================
// Step 58-B. Trajectory Input Preparation
// ============================================

public record TrajectoryInput(

        com.orbitlab.backend.dto.response.OrbitalElementResponse element,

        String orbitalData

) {
}


@Transactional(readOnly = true)
public TrajectoryInput prepareTrajectory(Long orbitalElementId) {

    if (orbitalElementId == null || orbitalElementId <= 0) {

        throw new InvalidRequestException(
                "Invalid orbital element ID."
        );
    }

    OrbitalElement element = orbitalRepository
            .findById(orbitalElementId)
            .orElseThrow(() ->
                    new ResourceNotFoundException(
                            "Orbital element not found."
                    )
            );

    String orbitalData = switch (element.getOrbitFormat()) {

        case OMM -> buildOmmData(List.of(element));

        case TLE -> buildTleData(List.of(element));

    };

    // Check TLE metadata against the stored orbital values.

    if (element.getOrbitFormat() == OrbitFormat.TLE) {

        String line2 = orbitalData.lines()
                .toList().get(2);

        try {

            double[] raw = {

                    Double.parseDouble(line2.substring(8, 16).strip()),

                    Double.parseDouble(line2.substring(17, 25).strip()),

                    Double.parseDouble("0." + line2.substring(26, 33)),

                    Double.parseDouble(line2.substring(34, 42).strip()),

                    Double.parseDouble(line2.substring(43, 51).strip()),

                    Double.parseDouble(line2.substring(52, 63).strip())

            };

            double[] stored = {

                    element.getInclinationDeg(),

                    element.getRaanDeg(),

                    element.getEccentricity(),

                    element.getArgumentOfPerigeeDeg(),

                    element.getMeanAnomalyDeg(),

                    element.getMeanMotionRevPerDay()

            };

            for (int i = 0; i < raw.length; i++) {

                if (!Double.isFinite(raw[i])
                        || raw[i] != stored[i]) {

                    throw new InvalidRequestException(
                            "TLE orbital values do not match stored values."
                    );
                }
            }

        } catch (NumberFormatException exception) {

            throw new InvalidRequestException(
                    "Invalid TLE orbital data."
            );
        }
    }

    return new TrajectoryInput(
            mapper.toResponse(element),
            orbitalData
    );
}
}