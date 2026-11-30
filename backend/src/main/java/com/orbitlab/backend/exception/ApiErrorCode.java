package com.orbitlab.backend.exception;

import org.springframework.http.HttpStatus;

public enum ApiErrorCode {

    INVALID_REQUEST(
            HttpStatus.BAD_REQUEST,
            "Invalid request."
    ),

    VALIDATION_FAILED(
            HttpStatus.BAD_REQUEST,
            "Request validation failed."
    ),

    MALFORMED_JSON(
            HttpStatus.BAD_REQUEST,
            "Malformed JSON request."
    ),

    RESOURCE_NOT_FOUND(
            HttpStatus.NOT_FOUND,
            "Requested resource was not found."
    ),

    DUPLICATE_RESOURCE(
            HttpStatus.CONFLICT,
            "Resource already exists."
    ),

    DATA_INTEGRITY_VIOLATION(
            HttpStatus.CONFLICT,
            "Request conflicts with database constraints."
    ),

    DATABASE_UNAVAILABLE(
            HttpStatus.SERVICE_UNAVAILABLE,
            "Database is temporarily unavailable."
    ),

    ENGINE_EXECUTION_FAILED(
            HttpStatus.INTERNAL_SERVER_ERROR,
            "Native analysis engine execution failed."
    ),

    REPORT_PARSING_FAILED(
            HttpStatus.INTERNAL_SERVER_ERROR,
            "Failed to process the analysis report."
    ),

    INTERNAL_SERVER_ERROR(
            HttpStatus.INTERNAL_SERVER_ERROR,
            "An unexpected server error occurred."
    );

    private final HttpStatus status;

    private final String message;

    ApiErrorCode(
            HttpStatus status,
            String message
    ) {

        this.status = status;
        this.message = message;
    }

    public HttpStatus getStatus() {
        return status;
    }

    public String getMessage() {
        return message;
    }
}