package com.orbitlab.backend.dto.response;

import com.orbitlab.backend.model.enums.OrbitFormat;

import java.time.Instant;

public record OrbitalElementResponse(

        Long id,

        Long noradId,

        String satelliteName,

        OrbitFormat orbitFormat,

        Instant epochUtc,

        double inclinationDeg,

        double eccentricity,

        double raanDeg,

        double argumentOfPerigeeDeg,

        double meanAnomalyDeg,

        double meanMotionRevPerDay,

        Double bstar,

        String sourceName,

        String rawData,

        Instant createdAt

) {
}