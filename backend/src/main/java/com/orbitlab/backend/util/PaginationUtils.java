package com.orbitlab.backend.util;

import com.orbitlab.backend.exception.InvalidRequestException;

import org.springframework.data.domain.PageRequest;
import org.springframework.data.domain.Pageable;
import org.springframework.data.domain.Sort;

public final class PaginationUtils {

    private static final int MAX_PAGE_SIZE = 100;

    private PaginationUtils() {
    }

    public static Pageable create(
            int page,
            int size,
            Sort sort
    ) {

        if (page < 0) {

            throw new InvalidRequestException(
                    "Page must be greater than or equal to 0."
            );
        }

        if (size < 1 || size > MAX_PAGE_SIZE) {

            throw new InvalidRequestException(
                    "Page size must be between 1 and "
                            + MAX_PAGE_SIZE + "."
            );
        }

        return PageRequest.of(page, size, sort);
    }
}