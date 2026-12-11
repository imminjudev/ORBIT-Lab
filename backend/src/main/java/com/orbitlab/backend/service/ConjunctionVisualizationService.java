package com.orbitlab.backend.service;

import java.io.IOException;
import java.io.InputStream;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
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
public class ConjunctionVisualizationService {

    private static final int INDEX_BYTES = 16;
    private static final int PAIR_BYTES = 16;
    private static final int MAX_FRAME_PAIRS = 200000;

    private final Path directory;


    public ConjunctionVisualizationService(
            @Value("${orbitlab.engine.project-root:..}")
            String root
    ) {

        directory = Path.of(root)
                .toAbsolutePath()
                .normalize()
                .resolve(
                    "data/processed/visualization/step75"
                );

    }


    private record Dataset(
            int frames,
            long pairs
    ) {

        long pairBytes() {

            return Math.multiplyExact(
                    pairs,
                    PAIR_BYTES
            );

        }

    }


    private Dataset dataset() throws IOException {

        Path marker = directory.resolve(
                "dataset.properties"
        );

        if (!Files.isRegularFile(marker)) {

            throw new ResponseStatusException(

                    HttpStatus.SERVICE_UNAVAILABLE,

                    "Conjunction dataset is not prepared"

            );

        }

        Properties properties = new Properties();

        try (
                InputStream input =
                    Files.newInputStream(marker)
        ) {

            properties.load(input);

        }

        int frames = Integer.parseInt(
                properties.getProperty("frames")
        );

        long pairs = Long.parseLong(
                properties.getProperty("pairs")
        );

        if (
                frames != 1441
                || pairs <= 0
                || pairs > (long) frames * MAX_FRAME_PAIRS
        ) {

            throw new IOException(
                    "Invalid conjunction dataset dimensions"
            );

        }

        Dataset data = new Dataset(
                frames,
                pairs
        );

        if (

                Files.size(
                        directory.resolve("index.bin")
                ) != (long) frames * INDEX_BYTES

                || Files.size(
                        directory.resolve("pairs.bin")
                ) != data.pairBytes()

        ) {

            throw new IOException(
                    "Conjunction binary size mismatch"
            );

        }

        return data;

    }


    private void readFully(
            FileChannel channel,
            ByteBuffer buffer,
            long offset
    ) throws IOException {

        while (buffer.hasRemaining()) {

            int read = channel.read(

                    buffer,

                    offset + buffer.position()

            );

            if (read <= 0) {

                throw new IOException(
                        "Incomplete binary read"
                );

            }

        }

    }


    public byte[] timeline() throws IOException {

        dataset();

        Path path = directory.resolve(
                "timeline.json"
        );

        if (Files.size(path) > 4L * 1024 * 1024) {

            throw new IOException(
                    "Timeline file too large"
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

        ByteBuffer entry = ByteBuffer
                .allocate(INDEX_BYTES)
                .order(ByteOrder.LITTLE_ENDIAN);

        try (

                FileChannel channel = FileChannel.open(

                        directory.resolve("index.bin"),

                        StandardOpenOption.READ

                )

        ) {

            readFully(
                    channel,
                    entry,
                    (long) index * INDEX_BYTES
            );

        }

        entry.flip();

        long offset = entry.getLong();
        long count = entry.getLong();

        if (
                offset < 0
                || offset % PAIR_BYTES != 0
                || count < 0
                || count > MAX_FRAME_PAIRS
        ) {

            throw new IOException(
                    "Invalid pair index record"
            );

        }

        long length = Math.multiplyExact(
                count,
                PAIR_BYTES
        );

        if (
                offset > data.pairBytes()
                || length > data.pairBytes() - offset
        ) {

            throw new IOException(
                    "Pair index exceeds binary file"
            );

        }

        ByteBuffer result = ByteBuffer.allocate(
                Math.toIntExact(length)
        );

        try (

                FileChannel channel = FileChannel.open(

                        directory.resolve("pairs.bin"),

                        StandardOpenOption.READ

                )

        ) {

            readFully(
                    channel,
                    result,
                    offset
            );

        }

        return result.array();

    }

}