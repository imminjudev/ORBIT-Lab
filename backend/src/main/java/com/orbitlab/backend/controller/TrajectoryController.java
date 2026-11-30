package com.orbitlab.backend.controller;

import com.orbitlab.backend.dto.response.TrajectoryResponse;
import com.orbitlab.backend.engine.TrajectoryEngineService;

import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;


@RestController
@RequestMapping("/api/v1/trajectory")
public class TrajectoryController {

    private final TrajectoryEngineService trajectoryEngineService;


    public TrajectoryController(

            TrajectoryEngineService trajectoryEngineService

    ) {

        this.trajectoryEngineService =
                trajectoryEngineService;

    }


    @GetMapping
    public TrajectoryResponse generateTrajectory(

            @RequestParam("orbitalElementId")
            Long orbitalElementId,

            @RequestParam("startUtc")
            String startUtc,

            @RequestParam(
                    value = "durationSeconds",
                    defaultValue = "7200"
            )
            int durationSeconds,

            @RequestParam(
                    value = "stepSeconds",
                    defaultValue = "30"
            )
            int stepSeconds

    ) {

        return trajectoryEngineService.generate(

                orbitalElementId,

                startUtc,

                durationSeconds,

                stepSeconds

        );

    }

}