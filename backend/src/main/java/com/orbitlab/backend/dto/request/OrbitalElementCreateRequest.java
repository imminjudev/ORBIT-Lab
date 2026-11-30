package com.orbitlab.backend.dto.request;

import com.orbitlab.backend.model.enums.OrbitFormat;

import jakarta.validation.constraints.*;

import java.time.Instant;

public record OrbitalElementCreateRequest(

        @NotNull
        @Positive
        Long noradId,

        @NotNull
        OrbitFormat orbitFormat,

        @NotNull
        Instant epochUtc,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax("180.0")
        Double inclinationDeg,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax(value = "1.0", inclusive = false)
        Double eccentricity,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax(value = "360.0", inclusive = false)
        Double raanDeg,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax(value = "360.0", inclusive = false)
        Double argumentOfPerigeeDeg,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax(value = "360.0", inclusive = false)
        Double meanAnomalyDeg,

        @NotNull
        @DecimalMin(value = "0.0", inclusive = false)
        @DecimalMax("100.0")
        Double meanMotionRevPerDay,

        @DecimalMin("-100.0")
        @DecimalMax("100.0")
        Double bstar,

        @Size(max = 255)
        String sourceName,

        @NotBlank
        @Size(max = 65535)
        String rawData

) {
}