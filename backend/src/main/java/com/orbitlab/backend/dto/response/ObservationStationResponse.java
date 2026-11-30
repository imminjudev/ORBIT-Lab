package com.orbitlab.backend.dto.response;

import java.time.Instant;

public record ObservationStationResponse(

        Long id,

        String name,

        double latitudeDeg,

        double longitudeDeg,

        double altitudeKm,

        Instant createdAt

) {
}