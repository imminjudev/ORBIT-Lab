package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.request.SatelliteCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.service.SatelliteService;
import com.orbitlab.backend.util.PaginationUtils;

import jakarta.validation.Valid;

import org.springframework.data.domain.Sort;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.util.UriComponentsBuilder;

@RestController
@RequestMapping("/api/v1/satellites")
public class SatelliteController {

    private final SatelliteService service;

    public SatelliteController(SatelliteService service) {
        this.service = service;
    }

    @PostMapping
    public ResponseEntity<SatelliteResponse> createSatellite(
            @Valid @RequestBody SatelliteCreateRequest request
    ) {

        SatelliteResponse response =
                service.createSatellite(request);

        return ResponseEntity.created(
                UriComponentsBuilder
                        .fromPath("/api/v1/satellites/{id}")
                        .buildAndExpand(response.noradId())
                        .toUri()
        ).body(response);
    }

    @GetMapping("/{noradId}")
    public ResponseEntity<SatelliteResponse> getSatellite(
            @PathVariable Long noradId
    ) {

        return ResponseEntity.ok(
                service.getSatellite(noradId)
        );
    }

    @GetMapping
    public ResponseEntity<PageResponse<SatelliteResponse>>
    getSatellites(
            @RequestParam(required = false) String keyword,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        return ResponseEntity.ok(
                service.getSatellites(
                        keyword,
                        PaginationUtils.create(
                                page,
                                size,
                                Sort.by("noradId").ascending()
                        )
                )
        );
    }
}