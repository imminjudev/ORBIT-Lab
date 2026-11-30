package com.orbitlab.backend.model.entity;

import com.orbitlab.backend.model.enums.AnalysisType;
import com.orbitlab.backend.model.enums.AnalysisStatus;

import jakarta.persistence.*;

import org.hibernate.annotations.JdbcTypeCode;
import org.hibernate.type.SqlTypes;

import java.time.LocalDateTime;
import java.time.ZoneOffset;
import java.util.UUID;

@Entity
@Table(name = "analysis_jobs")
public class AnalysisJob {

    @Id
    @Column(length = 36)
    private String id;

    @Enumerated(EnumType.STRING)
    @Column(name = "analysis_type", nullable = false)
    private AnalysisType analysisType;

    @Enumerated(EnumType.STRING)
    @Column(nullable = false)
    private AnalysisStatus status;

    @JdbcTypeCode(SqlTypes.JSON)
    @Column(
            name = "request_json",
            nullable = false,
            columnDefinition = "JSON"
    )
    private String requestJson;

    @Column(name = "error_message", columnDefinition = "TEXT")
    private String errorMessage;

    @Column(name = "created_at", nullable = false)
    private LocalDateTime createdAt;

    @Column(name = "started_at")
    private LocalDateTime startedAt;

    @Column(name = "completed_at")
    private LocalDateTime completedAt;

    protected AnalysisJob() {
    }

    public AnalysisJob(
            AnalysisType analysisType,
            String requestJson
    ) {
        this.id = UUID.randomUUID().toString();
        this.analysisType = analysisType;
        this.requestJson = requestJson;
        this.status = AnalysisStatus.PENDING;
        this.createdAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public void markRunning() {

        if (status != AnalysisStatus.PENDING) {
            throw new IllegalStateException(
                    "Only pending jobs can start."
            );
        }

        this.status = AnalysisStatus.RUNNING;
        this.startedAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public void markCompleted() {

        if (status != AnalysisStatus.RUNNING) {
            throw new IllegalStateException(
                    "Only running jobs can complete."
            );
        }

        this.status = AnalysisStatus.COMPLETED;
        this.completedAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public void markFailed(String errorMessage) {

        if (status != AnalysisStatus.RUNNING) {
            throw new IllegalStateException(
                    "Only running jobs can fail."
            );
        }

        this.status = AnalysisStatus.FAILED;
        this.errorMessage = errorMessage;
        this.completedAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public void markCancelled() {

        if (status != AnalysisStatus.PENDING
                && status != AnalysisStatus.RUNNING) {

            throw new IllegalStateException(
                    "Only pending or running jobs can be cancelled."
            );
        }

        this.status = AnalysisStatus.CANCELLED;
        this.completedAt = LocalDateTime.now(ZoneOffset.UTC);
    }

    public String getId() {
        return id;
    }

    public AnalysisType getAnalysisType() {
        return analysisType;
    }

    public AnalysisStatus getStatus() {
        return status;
    }

    public String getRequestJson() {
        return requestJson;
    }

    public String getErrorMessage() {
        return errorMessage;
    }

    public LocalDateTime getCreatedAt() {
        return createdAt;
    }

    public LocalDateTime getStartedAt() {
        return startedAt;
    }

    public LocalDateTime getCompletedAt() {
        return completedAt;
    }
}