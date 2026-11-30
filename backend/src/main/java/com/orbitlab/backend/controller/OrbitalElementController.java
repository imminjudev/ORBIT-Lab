package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.request.OrbitalElementCreateRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.model.enums.OrbitFormat;
import com.orbitlab.backend.service.OrbitalElementService;
import com.orbitlab.backend.util.PaginationUtils;

import jakarta.validation.Valid;

import org.springframework.data.domain.Sort;
import org.springframework.format.annotation.DateTimeFormat;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.util.UriComponentsBuilder;

import java.time.Instant;

@RestController
@RequestMapping("/api/v1")
public class OrbitalElementController {

    private final OrbitalElementService service;

    public OrbitalElementController(
            OrbitalElementService service
    ) {
        this.service = service;
    }

    @PostMapping("/orbital-elements")
    public ResponseEntity<OrbitalElementResponse>
    createOrbitalElement(
            @Valid @RequestBody OrbitalElementCreateRequest request
    ) {

        OrbitalElementResponse response =
                service.createOrbitalElement(request);

        return ResponseEntity.created(
                UriComponentsBuilder
                        .fromPath("/api/v1/orbital-elements/{id}")
                        .buildAndExpand(response.id())
                        .toUri()
        ).body(response);
    }

    @GetMapping("/orbital-elements/{id}")
    public ResponseEntity<OrbitalElementResponse>
    getOrbitalElement(
            @PathVariable Long id
    ) {

        return ResponseEntity.ok(
                service.getOrbitalElement(id)
        );
    }

    @GetMapping("/orbital-elements")
    public ResponseEntity<PageResponse<OrbitalElementResponse>>
    getOrbitalElements(
            @RequestParam(required = false) OrbitFormat format,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        return ResponseEntity.ok(
                service.getOrbitalElements(
                        format,
                        PaginationUtils.create(
                                page,
                                size,
                                Sort.by(
                                        Sort.Direction.DESC,
                                        "epochUtc",
                                        "id"
                                )
                        )
                )
        );
    }

    @GetMapping("/satellites/{noradId}/orbital-elements")
    public ResponseEntity<PageResponse<OrbitalElementResponse>>
    getSatelliteOrbitalElements(
            @PathVariable Long noradId,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        return ResponseEntity.ok(
                service.getSatelliteOrbitalElements(
                        noradId,
                        PaginationUtils.create(
                                page,
                                size,
                                Sort.unsorted()
                        )
                )
        );
    }

    @GetMapping(
            "/satellites/{noradId}/orbital-elements/latest"
    )
    public ResponseEntity<OrbitalElementResponse>
    getLatestOrbitalElement(
            @PathVariable Long noradId
    ) {

        return ResponseEntity.ok(
                service.getLatestOrbitalElement(noradId)
        );
    }

    @GetMapping(
            "/satellites/{noradId}/orbital-elements/at-epoch"
    )
    public ResponseEntity<OrbitalElementResponse>
    getOrbitalElementAtEpoch(
            @PathVariable Long noradId,

            @RequestParam
            @DateTimeFormat(iso = DateTimeFormat.ISO.DATE_TIME)
            Instant epochUtc
    ) {

        return ResponseEntity.ok(
                service.getOrbitalElementAtEpoch(
                        noradId,
                        epochUtc
                )
        );
    }
}