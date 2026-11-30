package com.orbitlab.backend.service;

import com.orbitlab.backend.dto.request.AstronomicalTargetCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.*;
import com.orbitlab.backend.mapper.EntityMapper;
import com.orbitlab.backend.model.entity.AstronomicalTarget;
import com.orbitlab.backend.repository.AstronomicalTargetRepository;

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
public class AstronomicalTargetService {

    private final AstronomicalTargetRepository repository;
    private final EntityMapper mapper;
    private final EntityManager entityManager;

    public AstronomicalTargetService(
            AstronomicalTargetRepository repository,
            EntityMapper mapper,
            EntityManager entityManager
    ) {
        this.repository = repository;
        this.mapper = mapper;
        this.entityManager = entityManager;
    }

    @Transactional
    public AstronomicalTargetResponse createTarget(
            @NotNull @Valid AstronomicalTargetCreateRequest request
    ) {

        String targetId = request.targetId().strip();

        if (repository.existsById(targetId)) {

            throw new DuplicateResourceException(
                    "Astronomical target already exists: "
                            + targetId
            );
        }

        AstronomicalTarget target =
                new AstronomicalTarget(
                        targetId,
                        request.name().strip(),
                        request.targetType(),
                        request.rightAscensionDeg(),
                        request.declinationDeg(),
                        request.apparentMagnitude()
                );

        entityManager.persist(target);
        entityManager.flush();

        return mapper.toResponse(target);
    }

    public AstronomicalTargetResponse getTarget(
            String targetId
    ) {

        AstronomicalTarget target = repository
                .findById(targetId)
                .orElseThrow(() ->
                        new ResourceNotFoundException(
                                "Astronomical target not found: "
                                        + targetId
                        )
                );

        return mapper.toResponse(target);
    }

    public PageResponse<AstronomicalTargetResponse>
    getTargets(
            String keyword,
            Pageable pageable
    ) {

        Page<AstronomicalTarget> targets;

        if (keyword == null || keyword.isBlank()) {

            targets = repository.findAll(pageable);

        } else {

            targets = repository
                    .findByNameContainingIgnoreCase(
                            keyword.strip(),
                            pageable
                    );
        }

        return PageResponse.from(
                targets.map(mapper::toResponse)
        );
    }

    public PageResponse<AstronomicalTargetResponse>
    getTargetsByType(
            String targetType,
            Pageable pageable
    ) {

        return PageResponse.from(
                repository
                        .findByTargetTypeIgnoreCase(
                                targetType,
                                pageable
                        )
                        .map(mapper::toResponse)
        );
    }

    public PageResponse<AstronomicalTargetResponse>
    getTargetsByMagnitude(
            Double maximumMagnitude,
            Pageable pageable
    ) {

        return PageResponse.from(
                repository
                        .findByApparentMagnitudeLessThanEqual(
                                maximumMagnitude,
                                pageable
                        )
                        .map(mapper::toResponse)
        );
    }
}