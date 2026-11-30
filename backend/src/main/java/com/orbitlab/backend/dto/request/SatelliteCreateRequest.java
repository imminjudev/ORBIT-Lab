package com.orbitlab.backend.dto.request;

import jakarta.validation.constraints.*;

public record SatelliteCreateRequest(

        @NotNull
        @Positive
        Long noradId,

        @NotBlank
        @Size(max = 150)
        String name,

        @Size(max = 32)
        String internationalDesignator

) {
}