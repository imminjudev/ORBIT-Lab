package com.orbitlab.backend.service;

import com.orbitlab.backend.dto.request.OrbitalElementCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.ResourceNotFoundException;
import com.orbitlab.backend.mapper.EntityMapper;
import com.orbitlab.backend.model.entity.OrbitalElement;
import com.orbitlab.backend.model.entity.Satellite;
import com.orbitlab.backend.model.enums.OrbitFormat;
import com.orbitlab.backend.repository.OrbitalElementRepository;
import com.orbitlab.backend.repository.SatelliteRepository;

import jakarta.validation.Valid;
import jakarta.validation.constraints.NotNull;

import org.springframework.data.domain.Page;
import org.springframework.data.domain.Pageable;
import org.springframework.stereotype.Service;
import org.springframework.transaction.annotation.Transactional;
import org.springframework.validation.annotation.Validated;

import java.time.Instant;
import java.time.LocalDateTime;
import java.time.ZoneOffset;

@Service
@Validated
@Transactional(readOnly = true)
public class OrbitalElementService {

    private final OrbitalElementRepository repository;
    private final SatelliteRepository satelliteRepository;
    private final EntityMapper mapper;

    public OrbitalElementService(
            OrbitalElementRepository repository,
            SatelliteRepository satelliteRepository,
            EntityMapper mapper
    ) {
        this.repository = repository;
        this.satelliteRepository = satelliteRepository;
        this.mapper = mapper;
    }

    private Satellite requireSatellite(Long noradId) {

        return satelliteRepository
                .findById(noradId)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Satellite not found: "
                                        + noradId
                        )
                );
    }

    @Transactional
    public OrbitalElementResponse createOrbitalElement(
            @NotNull @Valid OrbitalElementCreateRequest request
    ) {

        Satellite satellite = requireSatellite(
                request.noradId()
        );

        LocalDateTime epoch = LocalDateTime.ofInstant(
                request.epochUtc(),
                ZoneOffset.UTC
        );

        OrbitalElement element = new OrbitalElement(
                satellite,
                request.orbitFormat(),
                epoch,
                request.inclinationDeg(),
                request.eccentricity(),
                request.raanDeg(),
                request.argumentOfPerigeeDeg(),
                request.meanAnomalyDeg(),
                request.meanMotionRevPerDay(),
                request.bstar(),
                request.sourceName(),
                request.rawData()
        );

        OrbitalElement saved =
                repository.saveAndFlush(element);

        return mapper.toResponse(saved);
    }

    public OrbitalElementResponse getOrbitalElement(Long id) {

        OrbitalElement element = repository
                .findById(id)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Orbital element not found: " + id
                        )
                );

        return mapper.toResponse(element);
    }

    public PageResponse<OrbitalElementResponse>
    getOrbitalElements(
            OrbitFormat format,
            Pageable pageable
    ) {

        Page<OrbitalElement> elements =
                format == null
                        ? repository.findAll(pageable)
                        : repository.findByOrbitFormat(
                                format,
                                pageable
                        );

        return PageResponse.from(
                elements.map(mapper::toResponse)
        );
    }

    public PageResponse<OrbitalElementResponse>
    getSatelliteOrbitalElements(
            Long noradId,
            Pageable pageable
    ) {

        requireSatellite(noradId);

        return PageResponse.from(
                repository
                        .findBySatellite_NoradIdOrderByEpochUtcDescIdDesc(
                                noradId,
                                pageable
                        )
                        .map(mapper::toResponse)
        );
    }

    public OrbitalElementResponse getLatestOrbitalElement(
            Long noradId
    ) {

        requireSatellite(noradId);

        OrbitalElement element = repository
                .findFirstBySatellite_NoradIdOrderByEpochUtcDescIdDesc(
                        noradId
                )
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "No orbital elements for satellite: "
                                        + noradId
                        )
                );

        return mapper.toResponse(element);
    }

    public OrbitalElementResponse getOrbitalElementAtEpoch(
            Long noradId,
            @NotNull Instant epochUtc
    ) {

        requireSatellite(noradId);

        LocalDateTime epoch = LocalDateTime.ofInstant(
                epochUtc,
                ZoneOffset.UTC
        );

        OrbitalElement element = repository
                .findFirstBySatellite_NoradIdAndEpochUtcLessThanEqualOrderByEpochUtcDescIdDesc(
                        noradId,
                        epoch
                )
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "No orbital elements at or before: "
                                        + epochUtc
                        )
                );

        return mapper.toResponse(element);
    }
}