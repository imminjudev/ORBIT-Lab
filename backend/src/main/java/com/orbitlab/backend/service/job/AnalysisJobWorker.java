package com.orbitlab.backend.service.job;

import com.orbitlab.backend.engine.*;
import com.orbitlab.backend.engine.input.*;
import com.orbitlab.backend.engine.report.*;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import org.springframework.stereotype.Service;

@Service
public class AnalysisJobWorker {

    private static final Logger logger =
            LoggerFactory.getLogger(
                    AnalysisJobWorker.class
            );

    private final AnalysisJobTransactions transactions;

    private final EngineInputPreparer inputPreparer;

    private final AstronomyEngineService engineService;

    private final AstronomyReportParser reportParser;

    public AnalysisJobWorker(
            AnalysisJobTransactions transactions,
            EngineInputPreparer inputPreparer,
            AstronomyEngineService engineService,
            AstronomyReportParser reportParser
    ) {
        this.transactions = transactions;
        this.inputPreparer = inputPreparer;
        this.engineService = engineService;
        this.reportParser = reportParser;
    }

    public boolean runNext() {

        return transactions.nextPendingJobId()
                .map(this::runJob)
                .orElse(false);
    }

    public boolean runJob(String jobId) {

        var claimed = transactions.claim(jobId);

        if (claimed.isEmpty()) {

            return false;
        }

        logger.info(
                "Analysis job started: {}",
                jobId
        );

        try {

            // 1. Generate native engine input files.

            PreparedEngineInput input =
                    inputPreparer.prepare(
                            claimed.get()
                    );

            // 2. Execute C++ engine.

            EngineExecutionResult execution =
                    engineService.execute(
                            input.request(),
                            input.orbitFormat(),
                            input.orbitFile(),
                            input.indices(),
                            input.targetCatalog(),
                            input.station()
                    );

            // 3. Parse and validate report.

            ParsedAstronomyReport report =
                    reportParser.parse(
                            execution,
                            input.request().targetId(),
                            input.expectedSatelliteIds()
                    );

            // 4. Store result and complete job.

            transactions.complete(
                    jobId,
                    report
            );

            logger.info(
                    "Analysis job completed: {}, "
                            + "solutionFound={}, engineMs={}",
                    jobId,
                    report.hasSolution(),
                    report.performance()
                            .executionMilliseconds()
            );

        } catch (Exception exception) {

            logger.error(
                    "Analysis job failed: {}",
                    jobId,
                    exception
            );

            // Keep internal paths and stack traces
            // out of the public API response.

            String errorMessage =
                    "Analysis execution failed: "
                            + exception.getClass()
                                    .getSimpleName();

            transactions.fail(
                    jobId,
                    errorMessage
            );
        }

        return true;
    }
}