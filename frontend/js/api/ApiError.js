const ERROR_MESSAGES = Object.freeze({

    INVALID_REQUEST:
        "잘못된 요청입니다. 입력 내용을 확인해 주세요.",

    VALIDATION_FAILED:
        "입력값이 올바르지 않습니다.",

    MALFORMED_JSON:
        "요청 데이터의 형식이 올바르지 않습니다.",

    RESOURCE_NOT_FOUND:
        "요청한 데이터를 찾을 수 없습니다.",

    DUPLICATE_RESOURCE:
        "이미 등록된 데이터입니다.",

    DATA_INTEGRITY_VIOLATION:
        "데이터베이스 제약 조건에 위배되는 요청입니다.",

    DATABASE_UNAVAILABLE:
        "현재 데이터베이스에 연결할 수 없습니다.",

    ENGINE_EXECUTION_FAILED:
        "분석 엔진 실행 중 오류가 발생했습니다.",

    REPORT_PARSING_FAILED:
        "분석 보고서를 처리하지 못했습니다.",

    INTERNAL_SERVER_ERROR:
        "서버 내부 오류가 발생했습니다.",

    REQUEST_TIMEOUT:
        "서버 응답 시간이 초과되었습니다.",

    NETWORK_ERROR:
        "서버에 연결할 수 없습니다.",

    INVALID_RESPONSE:
        "서버 응답 형식이 올바르지 않습니다.",

    HTTP_400:
        "잘못된 요청입니다.",

    HTTP_404:
        "요청한 데이터를 찾을 수 없습니다.",

    HTTP_405:
        "지원하지 않는 요청 방식입니다.",

    HTTP_409:
        "기존 데이터와 충돌하는 요청입니다.",

    HTTP_415:
        "지원하지 않는 데이터 형식입니다.",

    HTTP_500:
        "서버 내부 오류가 발생했습니다.",

    HTTP_503:
        "현재 서버를 사용할 수 없습니다."

});


// ============================================
// Custom API Error
// ============================================

export class ApiError extends Error {

    constructor({

        status = 0,

        code = "UNKNOWN_ERROR",

        requestId = null,

        errors = [],

        detail = null

    } = {}) {

        const message =
            ERROR_MESSAGES[code]
            ?? ERROR_MESSAGES[`HTTP_${status}`]
            ?? "요청을 처리하는 중 오류가 발생했습니다.";

        super(message);

        this.name = "ApiError";

        this.status = status;

        this.code = code;

        this.requestId = requestId;

        this.errors = Array.isArray(errors)
            ? errors
            : [];

        this.detail = detail;

    }


    isNotFound() {

        return this.status === 404;

    }


    isValidationError() {

        return this.code === "VALIDATION_FAILED";

    }


    isConflict() {

        return this.status === 409;

    }


    isNetworkError() {

        return this.code === "NETWORK_ERROR";

    }


    isTimeout() {

        return this.code === "REQUEST_TIMEOUT";

    }


    isServerError() {

        return this.status >= 500
            && this.status < 600;

    }

}