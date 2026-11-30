export class ManagementModel {

    constructor({ load, create, pageSize = 10 }) {

        this.loadRecords = load;
        this.createRecord = create;
        this.pageSize = pageSize;

    }

    async list(filters, page = 0) {

        const response = await this.loadRecords(
            filters,
            page,
            this.pageSize
        );

        if (
            !Array.isArray(response?.content)
            || !Number.isSafeInteger(response.totalElements)
            || !Number.isSafeInteger(response.totalPages)
            || !Number.isSafeInteger(response.page)
        ) {

            throw new Error(
                "서버의 목록 응답 형식이 올바르지 않습니다."
            );

        }

        return response;

    }

    async create(data) {

        return this.createRecord(data);

    }

}


// ============================================
// Convert Single Record into Page
// ============================================

export function singleRecordPage(record) {

    const content = record == null ? [] : [record];

    return {

        content,

        page: 0,

        size: 1,

        totalElements: content.length,

        totalPages: content.length,

        first: true,

        last: true,

        empty: content.length === 0

    };

}


// ============================================
// Form Data Helpers
// ============================================

export function readNumber(formData, name) {

    const value = formData.get(name);

    if (value == null || String(value).trim() === "") {

        return null;

    }

    const number = Number(value);

    if (!Number.isFinite(number)) {

        throw new Error(
            "올바른 숫자를 입력해 주세요."
        );

    }

    return number;

}


export function readText(formData, name) {

    return String(
        formData.get(name) ?? ""
    ).trim();

}


export function validateNoradId(value) {

    const number = Number(value);

    if (
        !/^\d+$/.test(String(value))
        || !Number.isSafeInteger(number)
        || number < 1
        || number > 999999999
    ) {

        throw new Error(
            "NORAD ID는 1부터 999999999 사이의 정수여야 합니다."
        );

    }

    return number;

}


export function validateUtc(value) {

    const pattern =
        /^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d{1,6})?Z$/;

    if (
        !pattern.test(value)
        || !Number.isFinite(Date.parse(value))
    ) {

        throw new Error(
            "시각을 ISO 8601 UTC 형식으로 입력해 주세요. "
            + "예: 2026-11-25T21:53:31.475904Z"
        );

    }

    // Preserve original microsecond precision.
    return value;

}