import {
    astronomicalTargetApi
} from "../api/orbitApi.js";

import {
    ManagementController
} from "./managementController.js";

import {
    readText,
    readNumber,
    singleRecordPage
} from "../models/managementModel.js";

import {
    createRow,
    formatUtc,
    formatNumber
} from "../views/managementView.js";


// ============================================
// Target Type Configuration
// ============================================

const TARGET_TYPES = Object.freeze({

    STAR: "별",

    GALAXY: "은하",

    NEBULA: "성운",

    OPEN_CLUSTER: "산개 성단",

    GLOBULAR_CLUSTER: "구상 성단",

    OTHER: "기타"

});


// ============================================
// DOM Elements
// ============================================

const searchMode =
    document.getElementById("search-mode");

const searchKeyword =
    document.getElementById("search-keyword");

const searchType =
    document.getElementById("search-type");

const searchMagnitude =
    document.getElementById("search-magnitude");


// ============================================
// Search Field State
// ============================================

function setFieldState(fieldId, input, enabled) {

    document.getElementById(fieldId).hidden =
        !enabled;

    input.disabled = !enabled;

    input.required = enabled;

}


// ============================================
// Synchronize Search Form
// ============================================

function syncSearchForm() {

    const mode = searchMode.value;

    const keywordEnabled =
        mode === "id" || mode === "name";

    setFieldState(

        "keyword-field",

        searchKeyword,

        keywordEnabled

    );

    setFieldState(

        "type-field",

        searchType,

        mode === "type"

    );

    setFieldState(

        "magnitude-field",

        searchMagnitude,

        mode === "magnitude"

    );

    searchKeyword.placeholder =
        mode === "id"

            ? "예: M31"

            : "예: Andromeda";

}


// ============================================
// Target ID Validation
// ============================================

function validateTargetId(value) {

    if (!/^[A-Za-z0-9_-]{1,64}$/.test(value)) {

        throw new Error(

            "천체 ID는 영문, 숫자, 하이픈 및 밑줄로 "
            + "구성된 1~64자 문자열이어야 합니다."

        );

    }

    return value;

}


// ============================================
// Target Type Validation
// ============================================

function validateTargetType(value) {

    if (!Object.hasOwn(TARGET_TYPES, value)) {

        throw new Error(
            "올바른 천체 유형을 선택해 주세요."
        );

    }

    return value;

}


// ============================================
// Magnitude Validation
// ============================================

function validateMagnitude(value) {

    if (value === null) {

        return null;

    }

    if (
        !Number.isFinite(value)
        || value < -100
        || value > 100
    ) {

        throw new Error(

            "겉보기 등급은 -100 이상 100 이하로 "
            + "입력해 주세요."

        );

    }

    return value;

}


// ============================================
// Read Search Filters
// ============================================

function readFilters(formData) {

    const mode =
        readText(formData, "mode");

    switch (mode) {

        case "id":
        case "name": {

            const keyword =
                readText(formData, "keyword");

            if (!keyword) {

                throw new Error(
                    "검색어를 입력해 주세요."
                );

            }

            return {

                mode,

                keyword

            };

        }

        case "type":

            return {

                mode,

                targetType: validateTargetType(

                    readText(formData, "targetType")

                )

            };

        case "magnitude": {

            const maximumMagnitude =
                validateMagnitude(

                    readNumber(formData, "maximumMagnitude")

                );

            if (maximumMagnitude === null) {

                throw new Error(
                    "최대 겉보기 등급을 입력해 주세요."
                );

            }

            return {

                mode,

                maximumMagnitude

            };

        }

        default:

            return {

                mode: "all"

            };

    }

}


// ============================================
// Load Astronomical Targets
// ============================================

async function loadTargets(filters, page, size) {

    // Exact target ID lookup

    if (filters.mode === "id") {

        try {

            const target =
                await astronomicalTargetApi.getById(

                    filters.keyword

                );

            return singleRecordPage(target);

        } catch (error) {

            if (error.status === 404) {

                return singleRecordPage(null);

            }

            throw error;

        }

    }


    // Paginated target lookup

    const query = {

        page,

        size

    };

    switch (filters.mode) {

        case "name":

            query.keyword =
                filters.keyword;

            break;

        case "type":

            query.targetType =
                filters.targetType;

            break;

        case "magnitude":

            query.maximumMagnitude =
                filters.maximumMagnitude;

            break;

    }

    return astronomicalTargetApi.list(query);

}


// ============================================
// Read Registration Form
// ============================================

function readPayload(formData) {

    const targetId = validateTargetId(

        readText(formData, "targetId")

    );

    const name =
        readText(formData, "name");

    const targetType = validateTargetType(

        readText(formData, "targetType")

    );

    const rightAscensionDeg =
        readNumber(formData, "rightAscensionDeg");

    const declinationDeg =
        readNumber(formData, "declinationDeg");

    const apparentMagnitude =
        validateMagnitude(

            readNumber(formData, "apparentMagnitude")

        );


    // ========================================
    // Target Name Validation
    // ========================================

    if (!name || name.length > 150) {

        throw new Error(
            "천체 이름을 1~150자로 입력해 주세요."
        );

    }

    if (/[,"\x00-\x1F\x7F]/.test(name)) {

        throw new Error(

            "천체 이름에 쉼표, 큰따옴표 또는 "
            + "제어 문자를 사용할 수 없습니다."

        );

    }


    // ========================================
    // Right Ascension Validation
    // ========================================

    if (
        rightAscensionDeg === null
        || rightAscensionDeg < 0
        || rightAscensionDeg >= 360
    ) {

        throw new Error(

            "적경은 0도 이상 360도 미만이어야 합니다."

        );

    }


    // ========================================
    // Declination Validation
    // ========================================

    if (
        declinationDeg === null
        || declinationDeg < -90
        || declinationDeg > 90
    ) {

        throw new Error(

            "적위는 -90도 이상 +90도 이하이어야 합니다."

        );

    }

    return {

        targetId,

        name,

        targetType,

        rightAscensionDeg,

        declinationDeg,

        apparentMagnitude

    };

}


// ============================================
// Render Target Row
// ============================================

function renderTargetRow(target) {

    const targetType =
        TARGET_TYPES[target.targetType]
        ?? target.targetType
        ?? "--";

    return createRow([

        target.targetId,

        target.name,

        targetType,

        formatNumber(
            target.rightAscensionDeg,
            6
        ),

        formatNumber(
            target.declinationDeg,
            6
        ),

        formatNumber(
            target.apparentMagnitude,
            2
        ),

        formatUtc(
            target.createdAt
        )

    ]);

}


// ============================================
// Initialize Search Form
// ============================================

searchMode.addEventListener(

    "change",

    syncSearchForm

);

syncSearchForm();


// ============================================
// Initialize Astronomical Target Management
// ============================================

const controller = new ManagementController({

    columnCount: 7,

    pageSize: 10,

    load: loadTargets,

    create: data =>
        astronomicalTargetApi.create(data),

    readFilters,

    readPayload,

    renderRow: renderTargetRow,

    syncSearchForm,

    successMessage: target =>

        `천체가 등록되었습니다. `
        + `${target.name} `
        + `(ID: ${target.targetId})`

});


controller.initialize();