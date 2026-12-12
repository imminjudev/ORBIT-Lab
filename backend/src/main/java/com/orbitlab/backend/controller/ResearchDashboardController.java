package com.orbitlab.backend.controller;

import java.io.IOException;

import com.orbitlab.backend.service.ResearchDashboardService;

import org.springframework.http.CacheControl;
import org.springframework.http.MediaType;
import org.springframework.http.ResponseEntity;

import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;

@RestController
@RequestMapping("/api/v1/research")
public class ResearchDashboardController {

    private final ResearchDashboardService service;

    public ResearchDashboardController(
            ResearchDashboardService service
    ) {

        this.service = service;

    }

    @GetMapping(
            value = "/reports/{step}",
            produces = MediaType.APPLICATION_JSON_VALUE
    )
    public ResponseEntity<byte[]> report(

            @PathVariable("step") String step

    ) throws IOException {

        byte[] data = service.getReport(step);

        return ResponseEntity.ok()
                .cacheControl(CacheControl.noStore())
                .contentType(MediaType.APPLICATION_JSON)
                .contentLength(data.length)
                .body(data);

    }

}