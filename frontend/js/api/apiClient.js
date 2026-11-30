import { CONFIG } from "../config.js";

import { ApiError } from "./ApiError.js";


// ============================================
// URL Builder
// ============================================

function buildUrl(path, query = {}) {

    const url = new URL(

        `${CONFIG.API_BASE_URL}${path}`,

        window.location.origin

    );

    Object.entries(query ?? {}).forEach(

        ([key, value]) => {

            if (
                value === undefined
                || value === null
                || value === ""
            ) {

                return;

            }

            url.searchParams.set(

                key,

                String(value)

            );

        }

    );

    return url;

}


// ============================================
// JSON Response Parser
// ============================================

function parseJson(text) {

    if (!text.trim()) {

        return null;

    }

    try {

        return JSON.parse(text);

    } catch {

        return null;

    }

}


// ============================================
// HTTP Request
// ============================================

async function request(path, {

    method = "GET",

    query = {},

    body = undefined

} = {}) {

    const url = buildUrl(path, query);

    const headers = {

        "Accept":
            "application/json, application/problem+json"

    };

    if (body !== undefined) {

        headers["Content-Type"] =
            "application/json";

    }

    const requestBody = body !== undefined

        ? JSON.stringify(body)

        : undefined;

    const controller = new AbortController();

    const timeout = setTimeout(

        () => controller.abort(),

        CONFIG.REQUEST_TIMEOUT_MS

    );

    let responseStatus = 0;

    let requestId = null;

    try {

        const response = await fetch(

            url,

            {

                method,

                headers,

                body: requestBody,

                cache: "no-store",

                signal: controller.signal

            }

        );

        responseStatus = response.status;

        requestId = response.headers.get(
            "X-Request-ID"
        );

        const responseText =
            await response.text();

        const data =
            parseJson(responseText);


        // ====================================
        // HTTP Error
        // ====================================

        if (!response.ok) {

            throw new ApiError({

                status: response.status,

                code:
                    data?.errorCode
                    ?? `HTTP_${response.status}`,

                requestId:
                    requestId
                    ?? data?.requestId
                    ?? null,

                errors:
                    data?.errors ?? [],

                detail:
                    data?.detail ?? null

            });

        }


        // ====================================
        // Empty Response
        // ====================================

        if (response.status === 204) {

            return null;

        }


        // ====================================
        // Invalid JSON
        // ====================================

        if (data === null) {

            throw new ApiError({

                status: response.status,

                code: "INVALID_RESPONSE",

                requestId

            });

        }

        return data;

    } catch (error) {

        if (error instanceof ApiError) {

            throw error;

        }

        if (error.name === "AbortError") {

            throw new ApiError({

                status: responseStatus,

                code: "REQUEST_TIMEOUT",

                requestId

            });

        }

        throw new ApiError({

            status: responseStatus,

            code: "NETWORK_ERROR",

            requestId

        });

    } finally {

        clearTimeout(timeout);

    }

}


// ============================================
// HTTP GET
// ============================================

function get(path, query = {}) {

    return request(path, {

        method: "GET",

        query

    });

}


// ============================================
// HTTP POST
// ============================================

function post(path, body) {

    return request(path, {

        method: "POST",

        body

    });

}


// ============================================
// Public API Client
// ============================================

export const apiClient = Object.freeze({

    get,

    post

});