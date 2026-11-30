package com.orbitlab.backend.exception;

import com.orbitlab.backend.filter.RequestLoggingFilter;

import jakarta.validation.ConstraintViolationException;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import org.springframework.dao.DataAccessResourceFailureException;
import org.springframework.dao.DataIntegrityViolationException;
import org.springframework.http.HttpHeaders;
import org.springframework.http.HttpStatus;
import org.springframework.http.HttpStatusCode;
import org.springframework.http.ProblemDetail;
import org.springframework.http.ResponseEntity;
import org.springframework.http.converter.HttpMessageNotReadableException;
import org.springframework.transaction.CannotCreateTransactionException;
import org.springframework.web.bind.MethodArgumentNotValidException;
import org.springframework.web.bind.annotation.ExceptionHandler;
import org.springframework.web.bind.annotation.RestControllerAdvice;
import org.springframework.web.context.request.RequestAttributes;
import org.springframework.web.context.request.WebRequest;
import org.springframework.web.servlet.mvc.method.annotation.ResponseEntityExceptionHandler;

import java.time.Instant;
import java.util.Comparator;
import java.util.List;

@RestControllerAdvice
public class ApiExceptionHandler
        extends ResponseEntityExceptionHandler {

    private static final Logger logger =
            LoggerFactory.getLogger(
                    ApiExceptionHandler.class
            );

    public record ValidationError(
            String field,
            String message
    ) {
    }

    // ============================================
    // Resource Not Found
    // ============================================

    @ExceptionHandler(ResourceNotFoundException.class)
    public ResponseEntity<Object> handleResourceNotFound(
            ResourceNotFoundException exception,
            WebRequest request
    ) {

        return respond(
                ApiErrorCode.RESOURCE_NOT_FOUND,
                request
        );
    }

    // ============================================
    // Duplicate Resource
    // ============================================

    @ExceptionHandler(DuplicateResourceException.class)
    public ResponseEntity<Object> handleDuplicateResource(
            DuplicateResourceException exception,
            WebRequest request
    ) {

        return respond(
                ApiErrorCode.DUPLICATE_RESOURCE,
                request
        );
    }

    // ============================================
    // Invalid Request
    // ============================================

    @ExceptionHandler(InvalidRequestException.class)
    public ResponseEntity<Object> handleInvalidRequest(
            InvalidRequestException exception,
            WebRequest request
    ) {

        return respond(
                ApiErrorCode.INVALID_REQUEST,
                request
        );
    }

    // ============================================
    // Request Body Validation
    // ============================================

    @Override
    protected ResponseEntity<Object>
    handleMethodArgumentNotValid(
            MethodArgumentNotValidException exception,
            HttpHeaders headers,
            HttpStatusCode status,
            WebRequest request
    ) {

        List<ValidationError> errors =
                exception.getBindingResult()
                        .getAllErrors()
                        .stream()
                        .map(error -> {

                            String field =
                                    error instanceof
                                            org.springframework.validation.FieldError fieldError
                                            ? fieldError.getField()
                                            : error.getObjectName();

                            return new ValidationError(
                                    field,
                                    error.getDefaultMessage()
                            );
                        })
                        .sorted(
                                Comparator.comparing(
                                        ValidationError::field
                                )
                        )
                        .toList();

        ProblemDetail problem = createProblem(
                ApiErrorCode.VALIDATION_FAILED
        );

        problem.setProperty(
                "errors",
                errors
        );

        return handleExceptionInternal(
                exception,
                problem,
                headers,
                status,
                request
        );
    }

    // ============================================
    // Service Layer Validation
    // ============================================

    @ExceptionHandler(ConstraintViolationException.class)
    public ResponseEntity<Object> handleConstraintViolation(
            ConstraintViolationException exception,
            WebRequest request
    ) {

        List<ValidationError> errors =
                exception.getConstraintViolations()
                        .stream()
                        .map(violation ->
                                new ValidationError(
                                        violation
                                                .getPropertyPath()
                                                .toString(),
                                        violation.getMessage()
                                )
                        )
                        .sorted(
                                Comparator.comparing(
                                        ValidationError::field
                                )
                        )
                        .toList();

        ProblemDetail problem = createProblem(
                ApiErrorCode.VALIDATION_FAILED
        );

        problem.setProperty(
                "errors",
                errors
        );

        return createResponseEntity(
                problem,
                new HttpHeaders(),
                ApiErrorCode.VALIDATION_FAILED
                        .getStatus(),
                request
        );
    }

    // ============================================
    // Invalid JSON
    // ============================================

    @Override
    protected ResponseEntity<Object>
    handleHttpMessageNotReadable(
            HttpMessageNotReadableException exception,
            HttpHeaders headers,
            HttpStatusCode status,
            WebRequest request
    ) {

        ProblemDetail problem = createProblem(
                ApiErrorCode.MALFORMED_JSON
        );

        return handleExceptionInternal(
                exception,
                problem,
                headers,
                status,
                request
        );
    }

    // ============================================
    // Database Integrity
    // ============================================

    @ExceptionHandler(
            DataIntegrityViolationException.class
    )
    public ResponseEntity<Object>
    handleDataIntegrityViolation(
            DataIntegrityViolationException exception,
            WebRequest request
    ) {

        logger.warn(
                "Database integrity constraint violation."
        );

        return respond(
                ApiErrorCode.DATA_INTEGRITY_VIOLATION,
                request
        );
    }

    // ============================================
    // Database Connection
    // ============================================

    @ExceptionHandler({
            DataAccessResourceFailureException.class,
            CannotCreateTransactionException.class
    })
    public ResponseEntity<Object> handleDatabaseUnavailable(
            Exception exception,
            WebRequest request
    ) {

        logger.error(
                "Database operation unavailable.",
                exception
        );

        return respond(
                ApiErrorCode.DATABASE_UNAVAILABLE,
                request
        );
    }

    // ============================================
    // C++ Engine Failure
    // ============================================

    @ExceptionHandler(EngineExecutionException.class)
    public ResponseEntity<Object> handleEngineExecution(
            EngineExecutionException exception,
            WebRequest request
    ) {

        logger.error(
                "Native engine execution failed.",
                exception
        );

        return respond(
                ApiErrorCode.ENGINE_EXECUTION_FAILED,
                request
        );
    }

    // ============================================
    // Report Parsing Failure
    // ============================================

    @ExceptionHandler(ReportParsingException.class)
    public ResponseEntity<Object> handleReportParsing(
            ReportParsingException exception,
            WebRequest request
    ) {

        logger.error(
                "Astronomy report parsing failed.",
                exception
        );

        return respond(
                ApiErrorCode.REPORT_PARSING_FAILED,
                request
        );
    }

    // ============================================
    // Unexpected Server Error
    // ============================================

    @ExceptionHandler(Exception.class)
    public ResponseEntity<Object> handleUnexpectedException(
            Exception exception,
            WebRequest request
    ) {

        logger.error(
                "Unexpected server error.",
                exception
        );

        return respond(
                ApiErrorCode.INTERNAL_SERVER_ERROR,
                request
        );
    }

    // ============================================
    // Common ProblemDetail Creation
    // ============================================

    private ProblemDetail createProblem(
            ApiErrorCode errorCode
    ) {

        ProblemDetail problem =
                ProblemDetail.forStatusAndDetail(
                        errorCode.getStatus(),
                        errorCode.getMessage()
                );

        problem.setProperty(
                "errorCode",
                errorCode.name()
        );

        return problem;
    }

    private ResponseEntity<Object> respond(
            ApiErrorCode errorCode,
            WebRequest request
    ) {

        return createResponseEntity(
                createProblem(errorCode),
                new HttpHeaders(),
                errorCode.getStatus(),
                request
        );
    }

    // ============================================
    // Common HTTP Error Response
    // ============================================

    @Override
    protected ResponseEntity<Object> createResponseEntity(
            Object body,
            HttpHeaders headers,
            HttpStatusCode statusCode,
            WebRequest request
    ) {

        if (!(body instanceof ProblemDetail)
                && statusCode.isError()) {

            body = ProblemDetail.forStatus(statusCode);
        }

        if (body instanceof ProblemDetail problem) {

            var properties = problem.getProperties();

            // Standard Spring MVC errors:
            // preserve HTTP status, but hide internal details.
            if (properties == null
                    || !properties.containsKey("errorCode")) {

                problem.setProperty(
                        "errorCode",
                        "HTTP_" + statusCode.value()
                );

                HttpStatus status =
                        HttpStatus.resolve(
                                statusCode.value()
                        );

                if (statusCode.is5xxServerError()) {

                    problem.setDetail(
                            "An unexpected server error occurred."
                    );

                } else {

                    problem.setDetail(
                            status == null
                                    ? "HTTP request failed."
                                    : status.getReasonPhrase()
                    );
                }
            }

            problem.setProperty(
                    "timestamp",
                    Instant.now().toString()
            );

            Object requestId = request.getAttribute(
                    RequestLoggingFilter.REQUEST_ID_ATTRIBUTE,
                    RequestAttributes.SCOPE_REQUEST
            );

            if (requestId != null) {

                problem.setProperty(
                        "requestId",
                        requestId.toString()
                );
            }
        }

        return super.createResponseEntity(
                body,
                headers,
                statusCode,
                request
        );
    }
}