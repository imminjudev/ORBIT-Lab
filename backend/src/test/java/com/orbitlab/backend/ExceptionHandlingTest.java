package com.orbitlab.backend;

import com.orbitlab.backend.exception.*;
import com.orbitlab.backend.filter.RequestLoggingFilter;

import org.junit.jupiter.api.Test;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.boot.test.context.SpringBootTest;
import org.springframework.boot.webmvc.test.autoconfigure.AutoConfigureMockMvc;
import org.springframework.http.MediaType;
import org.springframework.http.ProblemDetail;
import org.springframework.mock.web.MockHttpServletRequest;
import org.springframework.test.web.servlet.MockMvc;
import org.springframework.web.context.request.ServletWebRequest;

import java.util.UUID;

import static org.hamcrest.Matchers.hasItems;
import static org.junit.jupiter.api.Assertions.*;
import static org.springframework.test.web.servlet.request.MockMvcRequestBuilders.*;
import static org.springframework.test.web.servlet.result.MockMvcResultMatchers.*;

@SpringBootTest(properties = "orbitlab.jobs.enabled=false")
@AutoConfigureMockMvc
class ExceptionHandlingTest {

    private static final String API = "/api/v1";

    @Autowired
    private MockMvc mockMvc;

    @Autowired
    private ApiExceptionHandler exceptionHandler;

    // ============================================
    // 1. Request Body Validation
    // ============================================

    @Test
    void testValidationErrorResponse() throws Exception {

        mockMvc.perform(
                post(API + "/satellites")
                        .contentType(
                                MediaType.APPLICATION_JSON
                        )
                        .content("""
                                {
                                    "noradId": -1,
                                    "name": ""
                                }
                                """)
        )
        .andExpect(status().isBadRequest())
        .andExpect(content().contentTypeCompatibleWith(
                MediaType.APPLICATION_PROBLEM_JSON
        ))
        .andExpect(jsonPath("$.status")
                .value(400))
        .andExpect(jsonPath("$.errorCode")
                .value("VALIDATION_FAILED"))
        .andExpect(jsonPath(
                "$.errors[*].field",
                hasItems("noradId", "name")
        ))
        .andExpect(jsonPath("$.timestamp").isString())
        .andExpect(jsonPath("$.requestId").isString());
    }

    // ============================================
    // 2. Invalid JSON
    // ============================================

    @Test
    void testMalformedJsonResponse() throws Exception {

        mockMvc.perform(
                post(API + "/satellites")
                        .contentType(
                                MediaType.APPLICATION_JSON
                        )
                        .content("{ invalid json }")
        )
        .andExpect(status().isBadRequest())
        .andExpect(jsonPath("$.errorCode")
                .value("MALFORMED_JSON"))
        .andExpect(jsonPath("$.detail")
                .value("Malformed JSON request."));
    }

    // ============================================
    // 3. Resource Not Found
    // ============================================

    @Test
    void testResourceNotFoundResponse() throws Exception {

        mockMvc.perform(
                get(
                        API + "/satellites/{id}",
                        Long.MAX_VALUE
                )
        )
        .andExpect(status().isNotFound())
        .andExpect(jsonPath("$.status")
                .value(404))
        .andExpect(jsonPath("$.errorCode")
                .value("RESOURCE_NOT_FOUND"))
        .andExpect(jsonPath("$.requestId")
                .isString());
    }

    // ============================================
    // 4. Invalid Pagination
    // ============================================

    @Test
    void testInvalidPaginationResponse() throws Exception {

        mockMvc.perform(
                get(API + "/satellites")
                        .param("page", "-1")
                        .param("size", "101")
        )
        .andExpect(status().isBadRequest())
        .andExpect(jsonPath("$.errorCode")
                .value("INVALID_REQUEST"));
    }

    // ============================================
    // 5. Invalid Enum Parameter
    // ============================================

    @Test
    void testInvalidEnumResponse() throws Exception {

        mockMvc.perform(
                get(API + "/orbital-elements")
                        .param("format", "INVALID")
        )
        .andExpect(status().isBadRequest())
        .andExpect(jsonPath("$.status")
                .value(400))
        .andExpect(jsonPath("$.errorCode")
                .value("HTTP_400"));
    }

    // ============================================
    // 6. Unsupported HTTP Method
    // ============================================

    @Test
    void testMethodNotAllowed() throws Exception {

        mockMvc.perform(
                delete(API + "/satellites/25544")
        )
        .andExpect(status().isMethodNotAllowed())
        .andExpect(jsonPath("$.status")
                .value(405))
        .andExpect(jsonPath("$.errorCode")
                .value("HTTP_405"));
    }

    // ============================================
    // 7. Unknown API Endpoint
    // ============================================

    @Test
    void testUnknownEndpoint() throws Exception {

        mockMvc.perform(
                get(API + "/nonexistent-endpoint")
        )
        .andExpect(status().isNotFound())
        .andExpect(jsonPath("$.status")
                .value(404))
        .andExpect(jsonPath("$.errorCode")
                .value("HTTP_404"));
    }

    // ============================================
    // 8. Request ID Generation
    // ============================================

    @Test
    void testUniqueRequestIds() throws Exception {

        var first = mockMvc.perform(
                get(API + "/system/info")
        )
        .andExpect(status().isOk())
        .andExpect(header().exists(
                RequestLoggingFilter.REQUEST_ID_HEADER
        ))
        .andReturn();

        var second = mockMvc.perform(
                get(API + "/system/info")
        )
        .andExpect(status().isOk())
        .andExpect(header().exists(
                RequestLoggingFilter.REQUEST_ID_HEADER
        ))
        .andReturn();

        String firstId =
                first.getResponse().getHeader(
                        RequestLoggingFilter.REQUEST_ID_HEADER
                );

        String secondId =
                second.getResponse().getHeader(
                        RequestLoggingFilter.REQUEST_ID_HEADER
                );

        assertNotNull(firstId);

        assertNotNull(secondId);

        assertDoesNotThrow(
                () -> UUID.fromString(firstId)
        );

        assertDoesNotThrow(
                () -> UUID.fromString(secondId)
        );

        assertNotEquals(
                firstId,
                secondId
        );
    }

    // ============================================
    // 9. Error Response Request ID
    // ============================================

    @Test
    void testErrorRequestIdMatchesHeader() throws Exception {

        var result = mockMvc.perform(
                get(API + "/satellites")
                        .param("page", "-1")
        )
        .andExpect(status().isBadRequest())
        .andReturn();

        String requestId =
                result.getResponse().getHeader(
                        RequestLoggingFilter.REQUEST_ID_HEADER
                );

        assertNotNull(requestId);

        assertTrue(
                result.getResponse()
                        .getContentAsString()
                        .contains(
                                "\"requestId\":\""
                                        + requestId + "\""
                        )
        );
    }

    // ============================================
    // Direct Exception Handler Tests
    // ============================================

    private ServletWebRequest createWebRequest() {

        MockHttpServletRequest request =
                new MockHttpServletRequest();

        request.setAttribute(
                RequestLoggingFilter.REQUEST_ID_ATTRIBUTE,
                UUID.randomUUID().toString()
        );

        return new ServletWebRequest(request);
    }

    // ============================================
    // 10. Engine Error
    // ============================================

    @Test
    void testEngineErrorDoesNotExposeInternalPath() {

        String internalPath =
                "D:/ORBIT-Lab/backend/target/engine.log";

        var response =
                exceptionHandler.handleEngineExecution(
                        new EngineExecutionException(
                                internalPath
                        ),
                        createWebRequest()
                );

        assertEquals(
                500,
                response.getStatusCode().value()
        );

        ProblemDetail problem = assertInstanceOf(
                ProblemDetail.class,
                response.getBody()
        );

        assertEquals(
                "ENGINE_EXECUTION_FAILED",
                problem.getProperties()
                        .get("errorCode")
        );

        assertFalse(
                problem.getDetail()
                        .contains(internalPath)
        );
    }

    // ============================================
    // 11. Report Parsing Error
    // ============================================

    @Test
    void testReportParsingErrorResponse() {

        var response =
                exceptionHandler.handleReportParsing(
                        new ReportParsingException(
                                "Internal report parsing details"
                        ),
                        createWebRequest()
                );

        assertEquals(
                500,
                response.getStatusCode().value()
        );

        ProblemDetail problem = assertInstanceOf(
                ProblemDetail.class,
                response.getBody()
        );

        assertEquals(
                "REPORT_PARSING_FAILED",
                problem.getProperties()
                        .get("errorCode")
        );

        assertEquals(
                "Failed to process the analysis report.",
                problem.getDetail()
        );
    }

    // ============================================
    // 12. Unexpected Error
    // ============================================

    @Test
    void testUnexpectedErrorResponse() {

        var response =
                exceptionHandler.handleUnexpectedException(
                        new IllegalStateException(
                                "Internal implementation details"
                        ),
                        createWebRequest()
                );

        assertEquals(
                500,
                response.getStatusCode().value()
        );

        ProblemDetail problem = assertInstanceOf(
                ProblemDetail.class,
                response.getBody()
        );

        assertEquals(
                "INTERNAL_SERVER_ERROR",
                problem.getProperties()
                        .get("errorCode")
        );

        assertEquals(
                "An unexpected server error occurred.",
                problem.getDetail()
        );

        assertNotNull(
                problem.getProperties()
                        .get("requestId")
        );
    }
}