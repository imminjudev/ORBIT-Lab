package com.orbitlab.backend.engine.report;

import com.orbitlab.backend.model.entity.AnalysisJob;
import com.orbitlab.backend.model.entity.AnalysisResult;
import com.orbitlab.backend.model.enums.AnalysisStatus;
import com.orbitlab.backend.model.enums.AnalysisType;

import org.springframework.stereotype.Component;

@Component
public class AstronomyResultMapper {

    public AnalysisResult toEntity(
            AnalysisJob job,
            ParsedAstronomyReport report
    ) {

        if (job == null || report == null) {

            throw new IllegalArgumentException(
                    "Analysis job and parsed report are required."
            );
        }

        if (job.getAnalysisType()
                != AnalysisType.ASTRONOMY_INTERFERENCE) {

            throw new IllegalArgumentException(
                    "Invalid analysis type for astronomy report."
            );
        }

        if (job.getStatus() != AnalysisStatus.RUNNING) {

            throw new IllegalStateException(
                    "Only running jobs can receive analysis results."
            );
        }

        return new AnalysisResult(
                job,
                report.schemaVersion(),
                report.rawJson(),
                report.performance()
                        .executionMilliseconds()
        );
    }
}