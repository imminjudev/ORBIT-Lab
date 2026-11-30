package com.orbitlab.backend;

import com.orbitlab.backend.dto.response.SystemInfoResponse;
import com.orbitlab.backend.service.SystemService;
import com.orbitlab.backend.service.impl.SystemServiceImpl;

import org.junit.jupiter.api.Test;

import java.time.Instant;

import static org.junit.jupiter.api.Assertions.*;

class SystemServiceTest {

    private final SystemService systemService =
            new SystemServiceImpl();

    @Test
    void testApplicationName() {

        SystemInfoResponse response =
                systemService.getSystemInfo();

        assertEquals(
                "ORBIT-Lab",
                response.applicationName()
        );
    }

    @Test
    void testBackendVersion() {

        assertEquals(
                "0.6.0-SNAPSHOT",
                systemService.getSystemInfo().backendVersion()
        );
    }

    @Test
    void testSystemStatus() {

        assertEquals(
                "RUNNING",
                systemService.getSystemInfo().status()
        );
    }

    @Test
    void testJavaVersion() {

        String version =
                systemService.getSystemInfo().javaVersion();

        assertNotNull(version);
        assertFalse(version.isBlank());
    }

    @Test
    void testTimestamp() {

        assertDoesNotThrow(() ->

                Instant.parse(
                        systemService.getSystemInfo().timestamp()
                )
        );
    }
}