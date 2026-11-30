package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.request.AstronomyAnalysisRequest;
import com.orbitlab.backend.dto.response.*;
import com.orbitlab.backend.model.enums.*;
import com.orbitlab.backend.service.AnalysisService;
import com.orbitlab.backend.util.PaginationUtils;

import jakarta.validation.Valid;

import org.springframework.data.domain.Sort;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.*;
import org.springframework.web.util.UriComponentsBuilder;

@RestController
@RequestMapping("/api/v1/analysis")
public class AnalysisController {

    private final AnalysisService service;

    public AnalysisController(AnalysisService service) {
        this.service = service;
    }

    @PostMapping("/jobs/astronomy")
    public ResponseEntity<AnalysisJobResponse> createAstronomyJob(
            @Valid @RequestBody AstronomyAnalysisRequest request
    ) {

        AnalysisJobResponse response =
                service.createAstronomyJob(request);

        return ResponseEntity.accepted()
                .location(
                        UriComponentsBuilder
                                .fromPath("/api/v1/analysis/jobs/{id}")
                                .buildAndExpand(response.id())
                                .toUri()
                )
                .body(response);
    }

    @GetMapping("/jobs/{jobId}")
    public ResponseEntity<AnalysisJobResponse> getJob(
            @PathVariable String jobId
    ) {

        return ResponseEntity.ok(
                service.getJob(jobId)
        );
    }

    @GetMapping("/jobs")
    public ResponseEntity<PageResponse<AnalysisJobResponse>>
    getJobs(
            @RequestParam(required = false) AnalysisType analysisType,
            @RequestParam(required = false) AnalysisStatus status,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        Sort sort = analysisType == null && status == null
                ? Sort.by(
                        Sort.Direction.DESC,
                        "createdAt",
                        "id"
                )
                : Sort.unsorted();

        return ResponseEntity.ok(
                service.getJobs(
                        analysisType,
                        status,
                        PaginationUtils.create(
                                page,
                                size,
                                sort
                        )
                )
        );
    }

    @GetMapping("/jobs/{jobId}/result")
    public ResponseEntity<AnalysisResultResponse> getResult(
            @PathVariable String jobId
    ) {

        return ResponseEntity.ok(
                service.getResult(jobId)
        );
    }

    @GetMapping("/results")
    public ResponseEntity<PageResponse<AnalysisResultResponse>>
    getResults(
            @RequestParam(required = false) AnalysisType analysisType,
            @RequestParam(defaultValue = "0") int page,
            @RequestParam(defaultValue = "20") int size
    ) {

        Sort sort = analysisType == null
                ? Sort.by(
                        Sort.Direction.DESC,
                        "createdAt",
                        "id"
                )
                : Sort.unsorted();

        return ResponseEntity.ok(
                service.getResults(
                        analysisType,
                        PaginationUtils.create(
                                page,
                                size,
                                sort
                        )
                )
        );
    }
}