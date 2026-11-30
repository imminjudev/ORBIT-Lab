package com.orbitlab.backend.engine;

import java.nio.file.Path;
import java.util.List;

public record EngineExecutionResult(

        String executionId,

        int exitCode,

        Path workspace,

        Path reportFile,

        Path logFile,

        double elapsedMilliseconds,

        List<String> command

) {

    public EngineExecutionResult {
        command = List.copyOf(command);
    }
}