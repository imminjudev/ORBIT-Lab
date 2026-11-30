package com.orbitlab.backend.engine;

import com.orbitlab.backend.exception.EngineExecutionException;

import org.springframework.stereotype.Component;

import java.io.IOException;
import java.nio.file.Path;
import java.time.Duration;
import java.util.List;
import java.util.concurrent.TimeUnit;

@Component
public class EngineProcessRunner {

    public record ProcessResult(
            int exitCode,
            double elapsedMilliseconds
    ) {
    }

    public ProcessResult run(
            List<String> command,
            Path workingDirectory,
            Path logFile,
            Duration timeout
    ) {

        if (command == null || command.isEmpty()) {
            throw new IllegalArgumentException(
                    "Process command must not be empty."
            );
        }

        if (timeout == null
                || timeout.isZero()
                || timeout.isNegative()) {

            throw new IllegalArgumentException(
                    "Process timeout must be positive."
            );
        }

        ProcessBuilder builder = new ProcessBuilder(command);

        builder.directory(workingDirectory.toFile());

        builder.redirectErrorStream(true);

        builder.redirectOutput(logFile.toFile());

        Process process = null;

        long start = System.nanoTime();

        try {

            process = builder.start();

            // The native engine does not require stdin.
            process.getOutputStream().close();

            boolean finished = process.waitFor(
                    Math.max(1L, timeout.toMillis()),
                    TimeUnit.MILLISECONDS
            );

            if (!finished) {

                process.destroyForcibly();

                boolean terminated = process.waitFor(
                        5,
                        TimeUnit.SECONDS
                );

                throw new EngineExecutionException(
                        "Engine execution timed out. "
                                + "Process terminated: " + terminated
                                + ". Log: " + logFile
                );
            }

            double elapsedMilliseconds =
                    (System.nanoTime() - start)
                            / 1_000_000.0;

            return new ProcessResult(
                    process.exitValue(),
                    elapsedMilliseconds
            );

        } catch (IOException exception) {

            throw new EngineExecutionException(
                    "Failed to execute native process. Log: "
                            + logFile,
                    exception
            );

        } catch (InterruptedException exception) {

            Thread.currentThread().interrupt();

            throw new EngineExecutionException(
                    "Engine execution was interrupted.",
                    exception
            );

        } finally {

            if (process != null && process.isAlive()) {
                process.destroyForcibly();
            }
        }
    }
}