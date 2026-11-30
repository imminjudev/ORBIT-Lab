package com.orbitlab.backend.model.entity;

import jakarta.persistence.*;

import org.hibernate.annotations.JdbcTypeCode;
import org.hibernate.type.SqlTypes;

import java.time.LocalDateTime;
import java.time.ZoneOffset;

@Entity
@Table(name = "analysis_results")
public class AnalysisResult {

    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @OneToOne(fetch = FetchType.LAZY, optional = false)
    @JoinColumn(
            name = "job_id",
            nullable = false,
            unique = true
    )
    private AnalysisJob job;

    @Column(
            name = "schema_version",
            nullable = false,
            length = 32
    )
    private String schemaVersion;

    @JdbcTypeCode(SqlTypes.JSON)
    @Column(
            name = "result_json",
            nullable = false,
            columnDefinition = "JSON"
    )
    private String resultJson;

    @Column(name = "execution_time_ms")
    private Double executionTimeMs;

    @Column(name = "created_at", nullable = false)
    private LocalDateTime createdAt;

    protected AnalysisResult() {
    }

    public AnalysisResult(
            AnalysisJob job,
            String schemaVersion,
            String resultJson,
            Double executionTimeMs
    ) {
        this.job = job;
        this.schemaVersion = schemaVersion;
        this.resultJson = resultJson;
        this.executionTimeMs = executionTimeMs;
        this.createdAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public Long getId() {
        return id;
    }

    public AnalysisJob getJob() {
        return job;
    }

    public String getSchemaVersion() {
        return schemaVersion;
    }

    public String getResultJson() {
        return resultJson;
    }

    public Double getExecutionTimeMs() {
        return executionTimeMs;
    }

    public LocalDateTime getCreatedAt() {
        return createdAt;
    }
}