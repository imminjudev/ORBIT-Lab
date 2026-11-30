package com.orbitlab.backend.service;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.*;
import com.orbitlab.backend.mapper.EntityMapper;
import com.orbitlab.backend.model.entity.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.repository.*;

import jakarta.persistence.EntityManager;
import jakarta.validation.Valid;
import jakarta.validation.constraints.NotNull;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.validation.annotation.Validated;

import java.util.HashSet;
import java.util.List;
import java.util.Set;

@Service
@Validated
@Transactional(readOnly = true)
public class AnalysisService {

    private final AnalysisJobRepository jobRepository;

    private final AnalysisResultRepository resultRepository;

    private final OrbitalElementRepository orbitalRepository;

    private final AstronomicalTargetRepository targetRepository;

    private final ObservationStationRepository stationRepository;

    private final EntityMapper mapper;

    private final EntityManager entityManager;

    public AnalysisService(
            AnalysisJobRepository jobRepository,
            AnalysisResultRepository resultRepository,
            OrbitalElementRepository orbitalRepository,
            AstronomicalTargetRepository targetRepository,
            ObservationStationRepository stationRepository,
            EntityMapper mapper,
            EntityManager entityManager
    ) {
        this.jobRepository = jobRepository;
        this.resultRepository = resultRepository;
        this.orbitalRepository = orbitalRepository;
        this.targetRepository = targetRepository;
        this.stationRepository = stationRepository;
        this.mapper = mapper;
        this.entityManager = entityManager;
    }

    // ============================================
    // Reference Validation
    // ============================================

    private void validateReferences(
            AstronomyAnalysisRequest request
    ) {

        if (!targetRepository.existsById(
                request.targetId()
        )) {

            throw new ResourceNotFoundException(
                    "Astronomical target not found: "
                            + request.targetId()
            );
        }

        if (!stationRepository.existsById(
                request.observationStationId()
        )) {

            throw new ResourceNotFoundException(
                    "Observation station not found: "
                            + request.observationStationId()
            );
        }

        List<OrbitalElement> elements =
                orbitalRepository.findAllById(
                        request.orbitalElementIds()
                );

        Set<Long> foundIds = new HashSet<>();

        for (OrbitalElement element : elements) {
            foundIds.add(element.getId());
        }

        for (Long id : request.orbitalElementIds()) {

            if (!foundIds.contains(id)) {

                throw new ResourceNotFoundException(
                        "Orbital element not found: " + id
                );
            }
        }

        Set<Long> satelliteIds = new HashSet<>();

        Set<OrbitFormat> formats = new HashSet<>();

        for (OrbitalElement element : elements) {

            Long noradId =
                    element.getSatellite().getNoradId();

            if (!satelliteIds.add(noradId)) {

                throw new InvalidRequestException(
                        "Multiple orbital elements selected "
                                + "for satellite: " + noradId
                );
            }

            formats.add(element.getOrbitFormat());
        }

        if (formats.size() > 1) {

            throw new InvalidRequestException(
                    "TLE and OMM cannot be mixed "
                            + "in a single analysis."
            );
        }
    }

    // ============================================
    // Create Astronomy Analysis Job
    // ============================================

    @Transactional
    public AnalysisJobResponse createAstronomyJob(
            @NotNull @Valid AstronomyAnalysisRequest request
    ) {

        validateReferences(request);

        String requestJson = mapper.toJson(request);

        AnalysisJob job = new AnalysisJob(
                AnalysisType.ASTRONOMY_INTERFERENCE,
                requestJson
        );

        entityManager.persist(job);
        entityManager.flush();

        return mapper.toResponse(job);
    }

    // ============================================
    // Get Analysis Job
    // ============================================

    private AnalysisJob requireJob(String jobId) {

        return jobRepository
                .findById(jobId)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Analysis job not found: "
                                        + jobId
                        )
                );
    }

    public AnalysisJobResponse getJob(String jobId) {

        return mapper.toResponse(
                requireJob(jobId)
        );
    }

    // ============================================
    // Get Analysis Jobs
    // ============================================

    public PageResponse<AnalysisJobResponse> getJobs(
            AnalysisType analysisType,
            AnalysisStatus status,
            Pageable pageable
    ) {

        Page<AnalysisJob> jobs;

        if (analysisType != null && status != null) {

            jobs = jobRepository
                    .findByAnalysisTypeAndStatusOrderByCreatedAtDescIdDesc(
                            analysisType,
                            status,
                            pageable
                    );

        } else if (analysisType != null) {

            jobs = jobRepository
                    .findByAnalysisTypeOrderByCreatedAtDescIdDesc(
                            analysisType,
                            pageable
                    );

        } else if (status != null) {

            jobs = jobRepository
                    .findByStatusOrderByCreatedAtAscIdAsc(
                            status,
                            pageable
                    );

        } else {

            jobs = jobRepository.findAll(pageable);
        }

        return PageResponse.from(
                jobs.map(mapper::toResponse)
        );
    }

    // ============================================
    // Get Analysis Result
    // ============================================

    public AnalysisResultResponse getResult(
            String jobId
    ) {

        requireJob(jobId);

        AnalysisResult result = resultRepository
                .findByJob_Id(jobId)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Analysis result not found: "
                                        + jobId
                        )
                );

        return mapper.toResponse(result);
    }

    // ============================================
    // Get Analysis Results
    // ============================================

    public PageResponse<AnalysisResultResponse>
    getResults(
            AnalysisType analysisType,
            Pageable pageable
    ) {

        Page<AnalysisResult> results =
                analysisType == null
                        ? resultRepository.findAll(pageable)
                        : resultRepository
                                .findByJob_AnalysisTypeOrderByCreatedAtDescIdDesc(
                                        analysisType,
                                        pageable
                                );

        return PageResponse.from(
                results.map(mapper::toResponse)
        );
    }

    public long countJobsByStatus(
            AnalysisStatus status
    ) {

        return jobRepository.countByStatus(status);
    }
}