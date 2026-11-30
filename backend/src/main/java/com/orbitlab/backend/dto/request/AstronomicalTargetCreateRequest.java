package com.orbitlab.backend.dto.request;

import jakarta.validation.constraints.*;

public record AstronomicalTargetCreateRequest(

        @NotBlank
        @Size(max = 64)
        String targetId,

        @NotBlank
        @Size(max = 150)
        String name,

        @Size(max = 64)
        String targetType,

        @NotNull
        @DecimalMin("0.0")
        @DecimalMax(value = "360.0", inclusive = false)
        Double rightAscensionDeg,

        @NotNull
        @DecimalMin("-90.0")
        @DecimalMax("90.0")
        Double declinationDeg,

        @DecimalMin("-100.0")
        @DecimalMax("100.0")
        Double apparentMagnitude

) {
}