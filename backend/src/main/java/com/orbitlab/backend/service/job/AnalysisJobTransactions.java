package com.orbitlab.backend.service.job;

import com.orbitlab.backend.engine.report.AstronomyResultMapper;
import com.orbitlab.backend.engine.report.ParsedAstronomyReport;
import com.orbitlab.backend.exception.ResourceNotFoundException;
import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.repository.*;

import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Propagation;
import org.springframework.transaction.annotation.Transactional;

import java.util.Optional;

@Service
public class AnalysisJobTransactions {

    private final AnalysisJobRepository jobRepository;

    private final AnalysisResultRepository resultRepository;

    private final AstronomyResultMapper resultMapper;

    public AnalysisJobTransactions(
            AnalysisJobRepository jobRepository,
            AnalysisResultRepository resultRepository,
            AstronomyResultMapper resultMapper
    ) {
        this.jobRepository = jobRepository;
        this.resultRepository = resultRepository;
        this.resultMapper = resultMapper;
    }

    @Transactional(readOnly = true)
    public Optional<String> nextPendingJobId() {

        return jobRepository
                .findFirstByAnalysisTypeAndStatusOrderByCreatedAtAscIdAsc(
                        AnalysisType.ASTRONOMY_INTERFERENCE,
                        AnalysisStatus.PENDING
                )
                .map(AnalysisJob::getId);
    }

    // ============================================
    // Claim Job
    // ============================================

    @Transactional(propagation = Propagation.REQUIRES_NEW)
    public Optional<String> claim(String jobId) {

        Optional<AnalysisJob> found =
                jobRepository.findLockedById(jobId);

        if (found.isEmpty()) {

            return Optional.empty();
        }

        AnalysisJob job = found.get();

        if (job.getStatus() != AnalysisStatus.PENDING
                || job.getAnalysisType()
                    != AnalysisType.ASTRONOMY_INTERFERENCE) {

            return Optional.empty();
        }

        job.markRunning();

        jobRepository.flush();

        return Optional.of(job.getRequestJson());
    }

    // ============================================
    // Complete Job and Save Result
    // ============================================

    @Transactional(propagation = Propagation.REQUIRES_NEW)
    public void complete(
            String jobId,
            ParsedAstronomyReport report
    ) {

        AnalysisJob job = requireLockedJob(jobId);

        if (job.getStatus() != AnalysisStatus.RUNNING) {

            throw new IllegalStateException(
                    "Only running jobs can complete."
            );
        }

        if (resultRepository.existsByJob_Id(jobId)) {

            throw new IllegalStateException(
                    "Analysis result already exists."
            );
        }

        AnalysisResult result =
                resultMapper.toEntity(job, report);

        resultRepository.saveAndFlush(result);

        job.markCompleted();

        jobRepository.flush();
    }

    // ============================================
    // Fail Job
    // ============================================

    @Transactional(propagation = Propagation.REQUIRES_NEW)
    public void fail(
            String jobId,
            String errorMessage
    ) {

        AnalysisJob job = requireLockedJob(jobId);

        if (job.getStatus() == AnalysisStatus.RUNNING) {

            job.markFailed(errorMessage);

            jobRepository.flush();
        }
    }

    private AnalysisJob requireLockedJob(String jobId) {

        return jobRepository
                .findLockedById(jobId)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Analysis job not found: " + jobId
                        )
                );
    }
}