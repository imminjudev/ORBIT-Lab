package com.orbitlab.backend.repository;

import com.orbitlab.backend.model.entity.AnalysisResult;
import com.orbitlab.backend.model.enums.AnalysisType;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.stereotype.Repository;

import java.util.Optional;

@Repository
public interface AnalysisResultRepository
        extends JpaRepository<AnalysisResult, Long> {

    Optional<AnalysisResult> findByJob_Id(
            String jobId
    );

    boolean existsByJob_Id(
            String jobId
    );

    Page<AnalysisResult>
    findBySchemaVersionOrderByCreatedAtDescIdDesc(
            String schemaVersion,
            Pageable pageable
    );

    Page<AnalysisResult>
    findByJob_AnalysisTypeOrderByCreatedAtDescIdDesc(
            AnalysisType analysisType,
            Pageable pageable
    );

    Page<AnalysisResult>
    findByExecutionTimeMsLessThanEqual(
            Double executionTimeMs,
            Pageable pageable
    );
}