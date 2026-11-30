package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.request.AstronomicalTargetCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.exception.InvalidRequestException;
import com.orbitlab.backend.service.AstronomicalTargetService;
import com.orbitlab.backend.util.PaginationUtils;

import jakarta.validation.Valid;

import org.springframework.data.domain.Pageable;
import org.springframework.data.domain.Sort;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.util.UriComponentsBuilder;

@RestController
@RequestMapping("/api/v1/astronomical-targets")
public class AstronomicalTargetController {

    private final AstronomicalTargetService service;

    public AstronomicalTargetController(
            AstronomicalTargetService service
    ) {
        this.service = service;
    }

    @PostMapping
    public ResponseEntity<AstronomicalTargetResponse>
    createTarget(
            @Valid @RequestBody AstronomicalTargetCreateRequest request
    ) {

        AstronomicalTargetResponse response =
                service.createTarget(request);

        return ResponseEntity.created(
                UriComponentsBuilder
                        .fromPath("/api/v1/astronomical-targets/{id}")
                        .encode()
                        .buildAndExpand(response.targetId())
                        .toUri()
        ).body(response);
    }

    @GetMapping("/{targetId}")
    public ResponseEntity<AstronomicalTargetResponse> getTarget(
            @PathVariable String targetId
    ) {

        return ResponseEntity.ok(
                service.getTarget(targetId)
        );
    }

    @GetMapping
    public ResponseEntity<PageResponse<AstronomicalTargetResponse>>
    getTargets(
            @RequestParam(required = false) String keyword,
            @RequestParam(required = false) String targetType,
            @RequestParam(required = false) Double maximumMagnitude,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        boolean hasKeyword =
                keyword != null && !keyword.isBlank();

        boolean hasType =
                targetType != null && !targetType.isBlank();

        int filterCount =
                (hasKeyword ? 1 : 0)
                        + (hasType ? 1 : 0)
                        + (maximumMagnitude != null ? 1 : 0);

        if (filterCount > 1) {

            throw new InvalidRequestException(
                    "Only one search filter may be used at a time."
            );
        }

        Pageable pageable = PaginationUtils.create(
                page,
                size,
                Sort.by("targetId").ascending()
        );

        if (hasType) {

            return ResponseEntity.ok(
                    service.getTargetsByType(
                            targetType.strip(),
                            pageable
                    )
            );
        }

        if (maximumMagnitude != null) {

            if (!Double.isFinite(maximumMagnitude)) {

                throw new InvalidRequestException(
                        "Maximum magnitude must be finite."
                );
            }

            return ResponseEntity.ok(
                    service.getTargetsByMagnitude(
                            maximumMagnitude,
                            pageable
                    )
            );
        }

        return ResponseEntity.ok(
                service.getTargets(
                        keyword,
                        pageable
                )
        );
    }
}