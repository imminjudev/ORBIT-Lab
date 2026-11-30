package com.orbitlab.backend.dto.response;

import java.time.Instant;

public record AstronomicalTargetResponse(

        String targetId,

        String name,

        String targetType,

        double rightAscensionDeg,

        double declinationDeg,

        Double apparentMagnitude,

        Instant createdAt

) {
}