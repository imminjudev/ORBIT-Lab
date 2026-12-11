package com.orbitlab.backend.controller;

import java.io.IOException;

import com.orbitlab.backend.service.LargeScaleVisualizationService;

import org.springframework.http.CacheControl;
import org.springframework.http.MediaType;
import org.springframework.http.ResponseEntity;

import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;


@RestController
@RequestMapping("/api/v1/visualization/large-scale")
public class LargeScaleVisualizationController {

    private final LargeScaleVisualizationService service;


    public LargeScaleVisualizationController(

            LargeScaleVisualizationService service

    ) {

        this.service = service;

    }


    @GetMapping(

            value = "/catalog",

            produces = MediaType.APPLICATION_JSON_VALUE

    )
    public ResponseEntity<byte[]> catalog()
            throws IOException {

        byte[] data = service.catalog();

        return ResponseEntity.ok()

                .cacheControl(CacheControl.noStore())

                .contentType(MediaType.APPLICATION_JSON)

                .contentLength(data.length)

                .body(data);

    }


    @GetMapping(

            value = "/frames/{index}",

            produces = MediaType.APPLICATION_OCTET_STREAM_VALUE

    )
    public ResponseEntity<byte[]> frame(

            @PathVariable("index") int index

    ) throws IOException {

        byte[] data = service.frame(index);

        return ResponseEntity.ok()

                .cacheControl(CacheControl.noStore())

                .contentType(
                        MediaType.APPLICATION_OCTET_STREAM
                )

                .contentLength(data.length)

                .body(data);

    }

}