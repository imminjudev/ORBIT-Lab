package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.response.SystemInfoResponse;
import com.orbitlab.backend.service.SystemService;

import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;

@RestController
@RequestMapping("/api/v1/system")
public class SystemController {

    private final SystemService systemService;

    public SystemController(
            SystemService systemService
    ) {
        this.systemService = systemService;
    }

    @GetMapping("/info")
    public ResponseEntity<SystemInfoResponse> getSystemInfo() {

        return ResponseEntity.ok(
                systemService.getSystemInfo()
        );
    }
}