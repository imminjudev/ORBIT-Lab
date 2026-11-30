package com.orbitlab.backend.engine.input;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.ObservationStationResponse;
import com.orbitlab.backend.model.enums.OrbitFormat;

import java.nio.file.Path;
import java.util.List;
import java.util.Set;

public record PreparedEngineInput(

        AstronomyAnalysisRequest request,

        OrbitFormat orbitFormat,

        Path inputDirectory,

        Path orbitFile,

        List<Integer> indices,

        Path targetCatalog,

        ObservationStationResponse station,

        Set<Long> expectedSatelliteIds

) {

    public PreparedEngineInput {

        indices = List.copyOf(indices);

        expectedSatelliteIds =
                Set.copyOf(expectedSatelliteIds);
    }
}