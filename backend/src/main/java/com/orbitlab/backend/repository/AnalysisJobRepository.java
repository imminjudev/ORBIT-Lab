package com.orbitlab.backend.repository;

import com.orbitlab.backend.model.entity.AnalysisJob;
import com.orbitlab.backend.model.enums.AnalysisType;
import com.orbitlab.backend.model.enums.AnalysisStatus;

import jakarta.persistence.LockModeType;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.data.jpa.repository.Lock;
import org.springframework.data.jpa.repository.Query;
import org.springframework.data.repository.query.Param;
import org.springframework.stereotype.Repository;

import java.time.LocalDateTime;
import java.util.Optional;

@Repository
public interface AnalysisJobRepository
        extends JpaRepository<AnalysisJob, String> {

    Page<AnalysisJob>
    findByStatusOrderByCreatedAtAscIdAsc(
            AnalysisStatus status,
            Pageable pageable
    );

    Page<AnalysisJob>
    findByAnalysisTypeOrderByCreatedAtDescIdDesc(
            AnalysisType analysisType,
            Pageable pageable
    );

    Page<AnalysisJob>
    findByAnalysisTypeAndStatusOrderByCreatedAtDescIdDesc(
            AnalysisType analysisType,
            AnalysisStatus status,
            Pageable pageable
    );

    Page<AnalysisJob>
    findByCreatedAtBetweenOrderByCreatedAtDescIdDesc(
            LocalDateTime startUtc,
            LocalDateTime endUtc,
            Pageable pageable
    );

    Optional<AnalysisJob>
    findFirstByAnalysisTypeAndStatusOrderByCreatedAtAscIdAsc(
            AnalysisType analysisType,
            AnalysisStatus status
    );

    @Lock(LockModeType.PESSIMISTIC_WRITE)
    @Query("""
            SELECT j
            FROM AnalysisJob j
            WHERE j.id = :id
            """)
    Optional<AnalysisJob> findLockedById(
            @Param("id") String id
    );

    long countByStatus(
            AnalysisStatus status
    );

    long countByAnalysisType(
            AnalysisType analysisType
    );

    long countByAnalysisTypeAndStatus(
            AnalysisType analysisType,
            AnalysisStatus status
    );
}