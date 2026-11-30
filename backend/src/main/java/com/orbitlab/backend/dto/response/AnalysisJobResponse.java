package com.orbitlab.backend.dto.response;

import com.orbitlab.backend.model.enums.AnalysisType;
import com.orbitlab.backend.model.enums.AnalysisStatus;

import java.time.Instant;
import java.util.Map;

public record AnalysisJobResponse(

        String id,

        AnalysisType analysisType,

        AnalysisStatus status,

        Map<String, Object> request,

        String errorMessage,

        Instant createdAt,

        Instant startedAt,

        Instant completedAt

) {
}