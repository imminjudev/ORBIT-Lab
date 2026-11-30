package com.orbitlab.backend.dto.response;

import com.orbitlab.backend.model.enums.AnalysisType;

import java.time.Instant;
import java.util.Map;

public record AnalysisResultResponse(

        Long id,

        String jobId,

        AnalysisType analysisType,

        String schemaVersion,

        Map<String, Object> result,

        Double executionTimeMs,

        Instant createdAt

) {
}