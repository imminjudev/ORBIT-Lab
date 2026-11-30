package com.orbitlab.backend.dto.response;

import java.util.List;

public record TrajectoryResponse(

        String schemaVersion,

        Long orbitalElementId,

        String satelliteName,

        Long noradId,

        String referenceFrame,

        String positionUnit,

        String source,

        String epochUtc,

        String startUtc,

        String endUtc,

        int stepSeconds,

        double executionTimeMs,

        List<Sample> samples

) {

    public TrajectoryResponse {

        samples = List.copyOf(samples);

    }


    public record Sample(

            String timestampUtc,

            Double xKm,

            Double yKm,

            Double zKm

    ) {
    }

}