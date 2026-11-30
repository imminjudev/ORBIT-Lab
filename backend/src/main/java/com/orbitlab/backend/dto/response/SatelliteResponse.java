package com.orbitlab.backend.dto.response;

import java.time.Instant;

public record SatelliteResponse(

        Long noradId,

        String name,

        String internationalDesignator,

        Instant createdAt

) {
}