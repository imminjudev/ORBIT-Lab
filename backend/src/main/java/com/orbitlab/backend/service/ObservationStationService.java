package com.orbitlab.backend.service;

import com.orbitlab.backend.dto.request.ObservationStationCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.ResourceNotFoundException;
import com.orbitlab.backend.mapper.EntityMapper;
import com.orbitlab.backend.model.entity.ObservationStation;
import com.orbitlab.backend.repository.ObservationStationRepository;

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
public class ObservationStationService {

    private final ObservationStationRepository repository;
    private final EntityMapper mapper;

    public ObservationStationService(
            ObservationStationRepository repository,
            EntityMapper mapper
    ) {
        this.repository = repository;
        this.mapper = mapper;
    }

    @Transactional
    public ObservationStationResponse createStation(
            @NotNull @Valid ObservationStationCreateRequest request
    ) {

        ObservationStation station =
                new ObservationStation(
                        request.name().strip(),
                        request.latitudeDeg(),
                        request.longitudeDeg(),
                        request.altitudeKm()
                );

        ObservationStation saved =
                repository.saveAndFlush(station);

        return mapper.toResponse(saved);
    }

    public ObservationStationResponse getStation(Long id) {

        ObservationStation station = repository
                .findById(id)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Observation station not found: "
                                        + id
                        )
                );

        return mapper.toResponse(station);
    }

    public PageResponse<ObservationStationResponse>
    getStations(
            String keyword,
            Pageable pageable
    ) {

        Page<ObservationStation> stations;

        if (keyword == null || keyword.isBlank()) {

            stations = repository.findAll(pageable);

        } else {

            stations = repository
                    .findByNameContainingIgnoreCase(
                            keyword.strip(),
                            pageable
                    );
        }

        return PageResponse.from(
                stations.map(mapper::toResponse)
        );
    }
}