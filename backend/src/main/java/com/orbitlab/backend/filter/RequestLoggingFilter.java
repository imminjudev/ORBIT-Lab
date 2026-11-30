package com.orbitlab.backend.filter;

import jakarta.servlet.FilterChain;
import jakarta.servlet.ServletException;
import jakarta.servlet.http.HttpServletRequest;
import jakarta.servlet.http.HttpServletResponse;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.slf4j.MDC;

import org.springframework.core.Ordered;
import org.springframework.core.annotation.Order;
import org.springframework.stereotype.Component;
import org.springframework.web.filter.OncePerRequestFilter;

import java.io.IOException;
import java.util.Locale;
import java.util.UUID;

@Component
@Order(Ordered.HIGHEST_PRECEDENCE)
public class RequestLoggingFilter
        extends OncePerRequestFilter {

    public static final String REQUEST_ID_HEADER =
            "X-Request-ID";

    public static final String REQUEST_ID_ATTRIBUTE =
            RequestLoggingFilter.class.getName()
                    + ".requestId";

    private static final Logger logger =
            LoggerFactory.getLogger(
                    RequestLoggingFilter.class
            );

    @Override
    protected void doFilterInternal(
            HttpServletRequest request,
            HttpServletResponse response,
            FilterChain filterChain
    ) throws ServletException, IOException {

        String requestId =
                UUID.randomUUID().toString();

        String previousRequestId =
                MDC.get("requestId");

        request.setAttribute(
                REQUEST_ID_ATTRIBUTE,
                requestId
        );

        response.setHeader(
                REQUEST_ID_HEADER,
                requestId
        );

        MDC.put("requestId", requestId);

        long start = System.nanoTime();

        boolean failed = false;

        try {

            logger.info(
                    "HTTP request started: method={}",
                    request.getMethod()
            );

            filterChain.doFilter(
                    request,
                    response
            );

        } catch (ServletException
                 | IOException
                 | RuntimeException exception) {

            failed = true;

            throw exception;

        } finally {

            double elapsedMilliseconds =
                    (System.nanoTime() - start)
                            / 1_000_000.0;

            String elapsed = String.format(
                    Locale.ROOT,
                    "%.3f",
                    elapsedMilliseconds
            );

            int status = response.getStatus();

            try {

                if (failed) {

                    logger.error(
                            "HTTP request aborted: "
                                    + "method={}, elapsedMs={}",
                            request.getMethod(),
                            elapsed
                    );

                } else if (status >= 500) {

                    logger.error(
                            "HTTP request completed: "
                                    + "method={}, status={}, elapsedMs={}",
                            request.getMethod(),
                            status,
                            elapsed
                    );

                } else if (status >= 400) {

                    logger.warn(
                            "HTTP request completed: "
                                    + "method={}, status={}, elapsedMs={}",
                            request.getMethod(),
                            status,
                            elapsed
                    );

                } else {

                    logger.info(
                            "HTTP request completed: "
                                    + "method={}, status={}, elapsedMs={}",
                            request.getMethod(),
                            status,
                            elapsed
                    );
                }

            } finally {

                if (previousRequestId == null) {

                    MDC.remove("requestId");

                } else {

                    MDC.put(
                            "requestId",
                            previousRequestId
                    );
                }
            }
        }
    }
}