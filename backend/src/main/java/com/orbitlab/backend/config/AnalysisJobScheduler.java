package com.orbitlab.backend.config;

import com.orbitlab.backend.service.job.AnalysisJobWorker;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.context.annotation.Configuration;
import org.springframework.scheduling.annotation.EnableScheduling;
import org.springframework.scheduling.annotation.Scheduled;

@Configuration
@EnableScheduling
@ConditionalOnProperty(
        prefix = "orbitlab.jobs",
        name = "enabled",
        havingValue = "true"
)
public class AnalysisJobScheduler {

    private static final Logger logger =
            LoggerFactory.getLogger(
                    AnalysisJobScheduler.class
            );

    private final AnalysisJobWorker worker;

    public AnalysisJobScheduler(
            AnalysisJobWorker worker
    ) {
        this.worker = worker;
    }

    @Scheduled(
            fixedDelayString =
                    "${orbitlab.jobs.poll-interval-ms:1000}",

            initialDelayString =
                    "${orbitlab.jobs.poll-interval-ms:1000}"
    )
    public void pollPendingJobs() {

        try {

            worker.runNext();

        } catch (Exception exception) {

            logger.error(
                    "Analysis job scheduler error.",
                    exception
            );
        }
    }
}