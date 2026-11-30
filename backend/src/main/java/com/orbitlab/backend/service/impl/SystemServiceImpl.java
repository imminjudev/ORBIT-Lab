package com.orbitlab.backend.service.impl;

import com.orbitlab.backend.dto.response.SystemInfoResponse;
import com.orbitlab.backend.service.SystemService;

import org.springframework.stereotype.Service;

import java.time.Instant;

@Service
public class SystemServiceImpl implements SystemService {

    @Override
    public SystemInfoResponse getSystemInfo() {

        return new SystemInfoResponse(

                "ORBIT-Lab",

                "0.6.0-SNAPSHOT",

                "RUNNING",

                System.getProperty("java.version"),

                Instant.now().toString()
        );
    }
}