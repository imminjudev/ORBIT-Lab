package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.request.ObservationStationCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.service.ObservationStationService;
import com.orbitlab.backend.util.PaginationUtils;

import jakarta.validation.Valid;

import org.springframework.data.domain.Sort;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.util.UriComponentsBuilder;

@RestController
@RequestMapping("/api/v1/observation-stations")
public class ObservationStationController {

    private final ObservationStationService service;

    public ObservationStationController(
            ObservationStationService service
    ) {
        this.service = service;
    }

    @PostMapping
    public ResponseEntity<ObservationStationResponse>
    createStation(
            @Valid @RequestBody ObservationStationCreateRequest request
    ) {

        ObservationStationResponse response =
                service.createStation(request);

        return ResponseEntity.created(
                UriComponentsBuilder
                        .fromPath("/api/v1/observation-stations/{id}")
                        .buildAndExpand(response.id())
                        .toUri()
        ).body(response);
    }

    @GetMapping("/{id}")
    public ResponseEntity<ObservationStationResponse>
    getStation(
            @PathVariable Long id
    ) {

        return ResponseEntity.ok(
                service.getStation(id)
        );
    }

    @GetMapping
    public ResponseEntity<PageResponse<ObservationStationResponse>>
    getStations(
            @RequestParam(required = false) String keyword,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        return ResponseEntity.ok(
                service.getStations(
                        keyword,
                        PaginationUtils.create(
                                page,
                                size,
                                Sort.by("id").ascending()
                        )
                )
        );
    }
}