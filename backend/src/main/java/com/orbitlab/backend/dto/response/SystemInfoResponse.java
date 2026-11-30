package com.orbitlab.backend.dto.response;

public record SystemInfoResponse(

        String applicationName,

        String backendVersion,

        String status,

        String javaVersion,

        String timestamp

) {
}