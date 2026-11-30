package com.orbitlab.backend.service;

import com.orbitlab.backend.dto.request.SatelliteCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.*;
import com.orbitlab.backend.mapper.EntityMapper;
import com.orbitlab.backend.model.entity.Satellite;
import com.orbitlab.backend.repository.SatelliteRepository;

import jakarta.persistence.EntityManager;
import jakarta.validation.Valid;
import jakarta.validation.constraints.NotNull;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.validation.annotation.Validated;

@Service
@Validated
@Transactional(readOnly = true)
public class SatelliteService {

    private final SatelliteRepository repository;
    private final EntityMapper mapper;
    private final EntityManager entityManager;

    public SatelliteService(
            SatelliteRepository repository,
            EntityMapper mapper,
            EntityManager entityManager
    ) {
        this.repository = repository;
        this.mapper = mapper;
        this.entityManager = entityManager;
    }

    @Transactional
    public SatelliteResponse createSatellite(
            @NotNull @Valid SatelliteCreateRequest request
    ) {

        if (repository.existsById(request.noradId())) {

            throw new DuplicateResourceException(
                    "Satellite already exists: "
                            + request.noradId()
            );
        }

        Satellite satellite = new Satellite(
                request.noradId(),
                request.name().strip(),
                request.internationalDesignator()
        );

        entityManager.persist(satellite);
        entityManager.flush();

        return mapper.toResponse(satellite);
    }

    public SatelliteResponse getSatellite(Long noradId) {

        Satellite satellite = repository
                .findById(noradId)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Satellite not found: "
                                        + noradId
                        )
                );

        return mapper.toResponse(satellite);
    }

    public PageResponse<SatelliteResponse> getSatellites(
            String keyword,
            Pageable pageable
    ) {

        Page<Satellite> satellites;

        if (keyword == null || keyword.isBlank()) {

            satellites = repository.findAll(pageable);

        } else {

            satellites = repository
                    .findByNameContainingIgnoreCase(
                            keyword.strip(),
                            pageable
                    );
        }

        return PageResponse.from(
                satellites.map(mapper::toResponse)
        );
    }
}