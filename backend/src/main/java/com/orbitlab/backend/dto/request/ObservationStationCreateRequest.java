package com.orbitlab.backend.dto.request;

import jakarta.validation.constraints.*;

public record ObservationStationCreateRequest(

        @NotBlank
        @Size(max = 150)
        String name,

        @NotNull
        @DecimalMin("-90.0")
        @DecimalMax("90.0")
        Double latitudeDeg,

        @NotNull
        @DecimalMin("-180.0")
        @DecimalMax("180.0")
        Double longitudeDeg,

        @NotNull
        @DecimalMin("-1.0")
        @DecimalMax("100.0")
        Double altitudeKm

) {
}