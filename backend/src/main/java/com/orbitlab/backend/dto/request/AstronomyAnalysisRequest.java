package com.orbitlab.backend.dto.request;

import com.fasterxml.jackson.annotation.JsonIgnore;

import jakarta.validation.constraints.*;

import java.math.BigDecimal;
import java.time.Duration;
import java.time.Instant;
import java.util.HashSet;
import java.util.List;

public record AstronomyAnalysisRequest(

        @NotEmpty
        @Size(max = 1000)
        List<@NotNull @Positive Long> orbitalElementIds,

        @NotBlank
        @Size(max = 64)
        String targetId,

        @NotNull
        @Positive
        Long observationStationId,

        @NotNull
        Instant earliestStartUtc,

        @NotNull
        Instant latestEndUtc,

        @NotNull
        @DecimalMin("0.001")
        @DecimalMax("86400")
        Double exposureSeconds,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax("86400")
        Double gapSeconds,

        @NotNull
        @Min(1)
        @Max(1000)
        Integer exposureCount,

        @NotBlank
        @Pattern(regexp = "circular|rectangular")
        String fovShape,

        @DecimalMin(value = "0", inclusive = false)
        @DecimalMax("10800")
        Double diameterArcmin,

        @DecimalMin(value = "0", inclusive = false)
        @DecimalMax("10800")
        Double widthArcmin,

        @DecimalMin(value = "0", inclusive = false)
        @DecimalMax("10800")
        Double heightArcmin,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax(value = "360.0", inclusive = false)
        Double positionAngleDeg,

        @NotNull
        @DecimalMin(value = "0.0", inclusive = false)
        @DecimalMax("100000")
        Double satelliteAreaM2,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax("1.0")
        Double reflectance,

        @NotBlank
        @Pattern(regexp = "geometric|brightness|balanced")
        String objective,

        @NotBlank
        @Pattern(regexp = "exhaustive|greedy")
        String strategy,

        @NotNull
        @DecimalMin("0.001")
        @DecimalMax("3600")
        Double searchStepSeconds,

        @NotNull
        @DecimalMin("0.001")
        @DecimalMax("3600")
        Double visibilityStepSeconds,

        @NotNull
        @DecimalMin("0.001")
        @DecimalMax("3600")
        Double crossingStepSeconds,

        @NotNull
        @DecimalMin("0.001")
        @DecimalMax("3600")
        Double brightnessStepSeconds,

        @NotNull
        Boolean requireDarkSky,

        @NotNull
        @DecimalMin("-30")
        @DecimalMax("40")
        Double limitingMagnitude,

        @NotNull
        @Min(1)
        @Max(10000)
        Integer maxCandidates

) {

    @JsonIgnore
    @AssertTrue(
            message = "Analysis window must be positive and at most 7 days."
    )
    public boolean isTimeWindowValid() {

        if (earliestStartUtc == null
                || latestEndUtc == null) {
            return true;
        }

        Duration window = Duration.between(
                earliestStartUtc,
                latestEndUtc
        );

        return !window.isNegative()
                && !window.isZero()
                && window.compareTo(Duration.ofDays(7)) <= 0;
    }

    @JsonIgnore
    @AssertTrue(
            message = "Observation session must fit inside the analysis window."
    )
    public boolean isSessionDurationValid() {

        if (earliestStartUtc == null
                || latestEndUtc == null
                || exposureSeconds == null
                || gapSeconds == null
                || exposureCount == null) {
            return true;
        }

        if (!Double.isFinite(exposureSeconds)
                || !Double.isFinite(gapSeconds)
                || exposureSeconds <= 0
                || gapSeconds < 0
                || exposureCount <= 0) {
            return false;
        }

        Duration window = Duration.between(
                earliestStartUtc,
                latestEndUtc
        );

        BigDecimal windowSeconds =
                BigDecimal.valueOf(window.getSeconds())
                        .add(BigDecimal.valueOf(
                                window.getNano(), 9
                        ));

        BigDecimal sessionSeconds =
                BigDecimal.valueOf(exposureSeconds)
                        .multiply(
                                BigDecimal.valueOf(exposureCount)
                        )
                        .add(
                                BigDecimal.valueOf(gapSeconds)
                                        .multiply(
                                                BigDecimal.valueOf(
                                                        exposureCount - 1L
                                                )
                                        )
                        );

        return sessionSeconds.compareTo(windowSeconds) <= 0;
    }

    @JsonIgnore
    @AssertTrue(
            message = "FOV dimensions must match the selected shape."
    )
    public boolean isFovConfigurationValid() {

        if (fovShape == null) {
            return true;
        }

        return switch (fovShape) {

            case "circular" ->
                    diameterArcmin != null
                            && widthArcmin == null
                            && heightArcmin == null;

            case "rectangular" ->
                    diameterArcmin == null
                            && widthArcmin != null
                            && heightArcmin != null;

            default -> false;
        };
    }

    @JsonIgnore
    @AssertTrue(
            message = "Orbital element IDs must not contain duplicates."
    )
    public boolean isOrbitalElementIdsUnique() {

        if (orbitalElementIds == null) {
            return true;
        }

        return new HashSet<>(orbitalElementIds).size()
                == orbitalElementIds.size();
    }
}