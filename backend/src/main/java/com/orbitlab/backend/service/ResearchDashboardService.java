package com.orbitlab.backend.service;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Set;

import org.springframework.beans.factory.annotation.Value;
import org.springframework.http.HttpStatus;
import org.springframework.stereotype.Service;
import org.springframework.web.server.ResponseStatusException;

@Service
public class ResearchDashboardService {

    private static final int MAX_REPORT_BYTES =
            16 * 1024 * 1024;

    private static final Set<String> ALLOWED_REPORTS =
            Set.of(
                "70", "71", "71b", "72", "73",
                "74", "75", "76", "77", "78"
            );

    private final Path directory;

    public ResearchDashboardService(
            @Value("${orbitlab.engine.project-root:..}")
            String root
    ) {

        this.directory = Path.of(root)
                .toAbsolutePath()
                .normalize()
                .resolve("docs/validation");

    }

    public byte[] getReport(String step)
            throws IOException {

        if (!ALLOWED_REPORTS.contains(step)) {

            throw new ResponseStatusException(
                    HttpStatus.NOT_FOUND,
                    "Unknown research report"
            );

        }

        Path path = directory.resolve(
                "large-scale-step" + step + ".json"
        );

        if (!Files.isRegularFile(path)) {

            throw new ResponseStatusException(
                    HttpStatus.NOT_FOUND,
                    "Research report not found"
            );

        }

        try (InputStream input = Files.newInputStream(path)) {

            byte[] data =
                    input.readNBytes(MAX_REPORT_BYTES + 1);

            if (
                    data.length == 0
                    || data.length > MAX_REPORT_BYTES
            ) {

                throw new IOException(
                        "Invalid research report size"
                );

            }

            return data;

        }

    }

}