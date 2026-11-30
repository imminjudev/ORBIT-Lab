package com.orbitlab.backend.mapper;

import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.dto.response.*;

import org.springframework.stereotype.Component;

import tools.jackson.core.type.TypeReference;
import tools.jackson.databind.json.JsonMapper;

import java.time.Instant;
import java.time.LocalDateTime;
import java.time.ZoneOffset;
import java.util.Map;

@Component
public class EntityMapper {

    private final JsonMapper jsonMapper;

    public EntityMapper(JsonMapper jsonMapper) {
        this.jsonMapper = jsonMapper;
    }

    private Instant toInstant(LocalDateTime value) {

        return value == null
                ? null
                : value.toInstant(ZoneOffset.UTC);
    }

    public String toJson(Object value) {

        return jsonMapper.writeValueAsString(value);
    }

    public Map<String, Object> toJsonObject(String json) {

        Map<String, Object> result = jsonMapper.readValue(
                json,
                new TypeReference<Map<String, Object>>() {}
        );

        if (result == null) {
            throw new IllegalStateException(
                    "Expected a JSON object."
            );
        }

        return result;
    }

    public SatelliteResponse toResponse(
            Satellite satellite
    ) {

        return new SatelliteResponse(
                satellite.getNoradId(),
                satellite.getName(),
                satellite.getInternationalDesignator(),
                toInstant(satellite.getCreatedAt())
        );
    }

    public OrbitalElementResponse toResponse(
            OrbitalElement element
    ) {

        return new OrbitalElementResponse(
                element.getId(),
                element.getSatellite().getNoradId(),
                element.getSatellite().getName(),
                element.getOrbitFormat(),
                toInstant(element.getEpochUtc()),
                element.getInclinationDeg(),
                element.getEccentricity(),
                element.getRaanDeg(),
                element.getArgumentOfPerigeeDeg(),
                element.getMeanAnomalyDeg(),
                element.getMeanMotionRevPerDay(),
                element.getBstar(),
                element.getSourceName(),
                element.getRawData(),
                toInstant(element.getCreatedAt())
        );
    }

    public AstronomicalTargetResponse toResponse(
            AstronomicalTarget target
    ) {

        return new AstronomicalTargetResponse(
                target.getTargetId(),
                target.getName(),
                target.getTargetType(),
                target.getRightAscensionDeg(),
                target.getDeclinationDeg(),
                target.getApparentMagnitude(),
                toInstant(target.getCreatedAt())
        );
    }

    public ObservationStationResponse toResponse(
            ObservationStation station
    ) {

        return new ObservationStationResponse(
                station.getId(),
                station.getName(),
                station.getLatitudeDeg(),
                station.getLongitudeDeg(),
                station.getAltitudeKm(),
                toInstant(station.getCreatedAt())
        );
    }

    public AnalysisJobResponse toResponse(
            AnalysisJob job
    ) {

        return new AnalysisJobResponse(
                job.getId(),
                job.getAnalysisType(),
                job.getStatus(),
                toJsonObject(job.getRequestJson()),
                job.getErrorMessage(),
                toInstant(job.getCreatedAt()),
                toInstant(job.getStartedAt()),
                toInstant(job.getCompletedAt())
        );
    }

    public AnalysisResultResponse toResponse(
            AnalysisResult result
    ) {

        return new AnalysisResultResponse(
                result.getId(),
                result.getJob().getId(),
                result.getJob().getAnalysisType(),
                result.getSchemaVersion(),
                toJsonObject(result.getResultJson()),
                result.getExecutionTimeMs(),
                toInstant(result.getCreatedAt())
        );
    }
}