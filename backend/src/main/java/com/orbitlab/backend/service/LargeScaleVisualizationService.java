package com.orbitlab.backend.service;

import java.io.IOException;
import java.io.InputStream;

import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;

import java.util.Properties;

import org.springframework.beans.factory.annotation.Value;
import org.springframework.http.HttpStatus;
import org.springframework.stereotype.Service;
import org.springframework.web.server.ResponseStatusException;


@Service
public class LargeScaleVisualizationService {

    private final Path directory;


    public LargeScaleVisualizationService(

            @Value("${orbitlab.engine.project-root:..}")
            String root

    ) {

        directory = Path.of(root)
                .toAbsolutePath()
                .normalize()
                .resolve(
                    "data/processed/visualization/step74"
                );

    }


    private record Dataset(
            int objects,
            int frames
    ) {

        int frameBytes() {

            return Math.multiplyExact(
                    objects,
                    24
            );

        }

        long totalBytes() {

            return (long) frameBytes() * frames;

        }

    }


    private Dataset dataset() throws IOException {

        Path marker = directory.resolve(
                "dataset.properties"
        );

        if (!Files.isRegularFile(marker)) {

            throw new ResponseStatusException(

                    HttpStatus.SERVICE_UNAVAILABLE,

                    "Visualization dataset is not prepared"

            );

        }

        Properties properties = new Properties();

        try (
                InputStream input =
                        Files.newInputStream(marker)
        ) {

            properties.load(input);

        }

        int objects = Integer.parseInt(
                properties.getProperty("objects")
        );

        int frames = Integer.parseInt(
                properties.getProperty("frames")
        );

        if (
                objects < 2
                || objects > 100000
                || frames != 1441
        ) {

            throw new IOException(
                    "Invalid dataset dimensions"
            );

        }

        Dataset result = new Dataset(
                objects,
                frames
        );

        if (
                Files.size(
                        directory.resolve("positions.bin")
                ) != result.totalBytes()
        ) {

            throw new IOException(
                    "Invalid position file size"
            );

        }

        return result;

    }


    public byte[] catalog() throws IOException {

        dataset();

        Path path = directory.resolve(
                "catalog.json"
        );

        if (
                Files.size(path)
                > 16L * 1024 * 1024
        ) {

            throw new IOException(
                    "Catalog exceeds size limit"
            );

        }

        return Files.readAllBytes(path);

    }


    public byte[] frame(int index)
            throws IOException {

        Dataset data = dataset();

        if (
                index < 0
                || index >= data.frames()
        ) {

            throw new ResponseStatusException(

                    HttpStatus.BAD_REQUEST,

                    "Invalid frame index"

            );

        }

        ByteBuffer buffer = ByteBuffer.allocate(
                data.frameBytes()
        );

        try (
                FileChannel channel = FileChannel.open(

                        directory.resolve("positions.bin"),

                        StandardOpenOption.READ

                )
        ) {

            long offset =
                    (long) index * data.frameBytes();

            while (buffer.hasRemaining()) {

                int read = channel.read(

                        buffer,

                        offset + buffer.position()

                );

                if (read <= 0) {

                    throw new IOException(
                            "Incomplete frame"
                    );

                }

            }

        }

        return buffer.array();

    }

}