import {
    orbitalElementApi
} from "../api/orbitApi.js";

import {
    ManagementController
} from "./managementController.js";

import {
    readText,
    readNumber,
    validateNoradId,
    validateUtc,
    singleRecordPage
} from "../models/managementModel.js";

import {
    createCell,
    createRow,
    formatUtc,
    formatNumber,
    formatError
} from "../views/managementView.js";


// ============================================
// OMM CSV Configuration
// ============================================

const OMM_HEADER =

    "OBJECT_NAME,OBJECT_ID,EPOCH,MEAN_MOTION,"
    + "ECCENTRICITY,INCLINATION,RA_OF_ASC_NODE,"
    + "ARG_OF_PERICENTER,MEAN_ANOMALY,EPHEMERIS_TYPE,"
    + "CLASSIFICATION_TYPE,NORAD_CAT_ID,ELEMENT_SET_NO,"
    + "REV_AT_EPOCH,BSTAR,MEAN_MOTION_DOT,MEAN_MOTION_DDOT";


// ============================================
// DOM Elements
// ============================================

const registrationForm =
    document.getElementById("registration-form");

const orbitFormat =
    document.getElementById("orbit-format");

const rawDataHint =
    document.getElementById("raw-data-hint");

const parseOmmButton =
    document.getElementById("parse-omm-button");

const searchMode =
    document.getElementById("search-mode");

const searchFormat =
    document.getElementById("search-format");

const searchNoradId =
    document.getElementById("search-norad-id");

const searchEpoch =
    document.getElementById("search-epoch");


// ============================================
// Registration Form State
// ============================================

function syncRegistrationForm() {

    const isOmm =
        orbitFormat.value === "OMM";

    parseOmmButton.disabled = !isOmm;

    rawDataHint.textContent = isOmm

        ? "OMM CSV 헤더와 데이터 한 행 또는 데이터 한 행을 입력합니다."

        : "TLE 원본 두 줄을 입력합니다. "
            + "각 줄은 69자이며, 첫 줄 앞에 위성 이름을 추가할 수 있습니다.";

}


// ============================================
// Search Form State
// ============================================

function syncSearchForm() {

    const mode =
        searchMode.value;

    const all =
        mode === "all";

    const epoch =
        mode === "epoch";

    searchFormat.disabled = !all;

    searchNoradId.disabled = all;

    searchNoradId.required = !all;

    searchEpoch.disabled = !epoch;

    searchEpoch.required = epoch;

    document.getElementById(
        "epoch-search-field"
    ).hidden = !epoch;

}


// ============================================
// OMM CSV Parser
// ============================================

function parseOmmData(rawData) {

    const lines = rawData

        .replace(/^\uFEFF/, "")

        .split(/\r?\n/)

        .map(line => line.trim())

        .filter(Boolean);

    let record;

    if (lines.length === 1) {

        record = lines[0];

    } else if (
        lines.length === 2
        && lines[0] === OMM_HEADER
    ) {

        record = lines[1];

    } else {

        throw new Error(

            "OMM CSV 데이터 한 행 또는 지정된 헤더와 "
            + "데이터 한 행을 입력해 주세요."

        );

    }

    if (record.includes('"')) {

        throw new Error(
            "현재 따옴표가 포함된 CSV 데이터는 지원하지 않습니다."
        );

    }

    const fields = record.split(",");

    if (fields.length !== 17) {

        throw new Error(
            "OMM CSV에는 17개의 필드가 필요합니다."
        );

    }

    let epoch = fields[2].trim();

    if (!epoch.endsWith("Z")) {

        epoch += "Z";

    }

    const values = {

        noradId:
            validateNoradId(fields[11].trim()),

        epochUtc:
            validateUtc(epoch),

        meanMotionRevPerDay:
            fields[3].trim(),

        eccentricity:
            fields[4].trim(),

        inclinationDeg:
            fields[5].trim(),

        raanDeg:
            fields[6].trim(),

        argumentOfPerigeeDeg:
            fields[7].trim(),

        meanAnomalyDeg:
            fields[8].trim(),

        bstar:
            fields[14].trim()

    };

    for (const [key, value] of Object.entries(values)) {

        if (key === "epochUtc") {

            continue;

        }

        if (
            String(value).trim() === ""
            || !Number.isFinite(Number(value))
        ) {

            throw new Error(
                `OMM 수치 필드를 확인해 주세요: ${key}`
            );

        }

    }

    return {

        values,

        record

    };

}


// ============================================
// Populate OMM Fields
// ============================================

function populateOmmFields() {

    try {

        const rawInput =
            registrationForm.elements.namedItem(
                "rawData"
            );

        const parsed =
            parseOmmData(rawInput.value);

        Object.entries(parsed.values).forEach(

            ([name, value]) => {

                const input =
                    registrationForm.elements.namedItem(name);

                if (input) {

                    input.value = String(value);

                }

            }

        );

        // Store a single canonical data row.
        rawInput.value = parsed.record;

        controller.view.showRegistrationMessage(

            "OMM 원본에서 궤도 요소를 입력했습니다. "
            + "입력값을 확인한 뒤 등록해 주세요."

        );

    } catch (error) {

        controller.view.showRegistrationMessage(

            formatError(error),

            true

        );

    }

}


// ============================================
// Read Registration Form
// ============================================

function readPayload(formData) {

    const data = {

        noradId: validateNoradId(

            readText(formData, "noradId")

        ),

        orbitFormat:
            readText(formData, "orbitFormat"),

        epochUtc: validateUtc(

            readText(formData, "epochUtc")

        ),

        inclinationDeg:
            readNumber(formData, "inclinationDeg"),

        eccentricity:
            readNumber(formData, "eccentricity"),

        raanDeg:
            readNumber(formData, "raanDeg"),

        argumentOfPerigeeDeg:
            readNumber(formData, "argumentOfPerigeeDeg"),

        meanAnomalyDeg:
            readNumber(formData, "meanAnomalyDeg"),

        meanMotionRevPerDay:
            readNumber(formData, "meanMotionRevPerDay"),

        bstar:
            readNumber(formData, "bstar"),

        sourceName:
            readText(formData, "sourceName") || null,

        rawData:
            readText(formData, "rawData")

    };


    // ========================================
    // Orbital Parameter Validation
    // ========================================

    if (
        data.eccentricity === null
        || data.eccentricity < 0
        || data.eccentricity >= 1
    ) {

        throw new Error(
            "이심률은 0 이상 1 미만이어야 합니다."
        );

    }

    for (const field of [

        "raanDeg",
        "argumentOfPerigeeDeg",
        "meanAnomalyDeg"

    ]) {

        if (
            data[field] === null
            || data[field] < 0
            || data[field] >= 360
        ) {

            throw new Error(
                "승교점 적경, 근지점 편각, 평균 근점 이각은 "
                + "0도 이상 360도 미만이어야 합니다."
            );

        }

    }

    if (
        data.meanMotionRevPerDay === null
        || data.meanMotionRevPerDay <= 0
        || data.meanMotionRevPerDay > 100
    ) {

        throw new Error(
            "평균 운동은 0보다 크고 100 이하이어야 합니다."
        );

    }

    if (!data.rawData) {

        throw new Error(
            "원본 궤도 데이터를 입력해 주세요."
        );

    }


    // ========================================
    // OMM Consistency Validation
    // ========================================

    if (data.orbitFormat === "OMM") {

        const parsed =
            parseOmmData(data.rawData);

        const expected = parsed.values;

        const numericFields = [

            "noradId",
            "inclinationDeg",
            "eccentricity",
            "raanDeg",
            "argumentOfPerigeeDeg",
            "meanAnomalyDeg",
            "meanMotionRevPerDay",
            "bstar"

        ];

        for (const field of numericFields) {

            if (
                data[field] !== null
                && data[field] !== Number(expected[field])
            ) {

                throw new Error(

                    "입력한 궤도 요소와 OMM 원본이 일치하지 않습니다. "
                    + "자동 입력 버튼을 다시 사용해 주세요."

                );

            }

        }

        // Normalize fractional seconds for comparison
        // without converting to JavaScript Date.

        const normalizeEpoch = value => {

            const parts = value
                .replace(/Z$/, "")
                .split(".");

            return parts[0]
                + "."
                + (parts[1] ?? "").padEnd(6, "0")
                + "Z";

        };

        if (
            normalizeEpoch(data.epochUtc)
            !== normalizeEpoch(expected.epochUtc)
        ) {

            throw new Error(
                "기준 시각이 OMM 원본과 일치하지 않습니다."
            );

        }

        data.rawData = parsed.record;

    }


    // ========================================
    // Basic TLE Validation
    // ========================================

    if (data.orbitFormat === "TLE") {

        const lines = data.rawData

            .split(/\r?\n/)

            .filter(line => line.trim() !== "");

        if (![2, 3].includes(lines.length)) {

            throw new Error(
                "TLE 원본은 두 줄 또는 위성 이름을 포함한 세 줄이어야 합니다."
            );

        }

        const [line1, line2] =
            lines.slice(-2);

        if (
            line1.length !== 69
            || line2.length !== 69
            || !line1.startsWith("1 ")
            || !line2.startsWith("2 ")
        ) {

            throw new Error(
                "TLE 원본의 줄 길이와 형식을 확인해 주세요."
            );

        }

        if (
            Number(line1.slice(2, 7)) !== data.noradId
            || Number(line2.slice(2, 7)) !== data.noradId
        ) {

            throw new Error(
                "TLE 원본과 NORAD ID가 일치하지 않습니다."
            );

        }

    }

    return data;

}


// ============================================
// Read Search Filters
// ============================================

function readFilters(formData) {

    const mode =
        readText(formData, "mode");

    if (mode === "all") {

        return {

            mode,

            format:
                readText(formData, "format")

        };

    }

    const filters = {

        mode,

        noradId: validateNoradId(

            readText(formData, "noradId")

        )

    };

    if (mode === "epoch") {

        filters.epochUtc = validateUtc(

            readText(formData, "epochUtc")

        );

    }

    return filters;

}


// ============================================
// Load Orbital Elements
// ============================================

async function loadOrbitalElements(filters, page, size) {

    if (filters.mode === "all") {

        return orbitalElementApi.list({

            page,

            size,

            format:
                filters.format || undefined

        });

    }

    if (filters.mode === "history") {

        return orbitalElementApi.listBySatellite(

            filters.noradId,

            { page, size }

        );

    }

    try {

        let record;

        if (filters.mode === "latest") {

            record =
                await orbitalElementApi.getLatest(
                    filters.noradId
                );

        } else {

            record =
                await orbitalElementApi.getAtEpoch(

                    filters.noradId,

                    filters.epochUtc

                );

        }

        return singleRecordPage(record);

    } catch (error) {

        if (error.status === 404) {

            return singleRecordPage(null);

        }

        throw error;

    }

}


// ============================================
// Render Orbital Element Row
// ============================================

function renderOrbitalElementRow(record) {

    const row = createRow([

        record.id,

        record.noradId,

        record.satelliteName,

        record.orbitFormat,

        formatUtc(record.epochUtc),

        formatNumber(record.inclinationDeg, 4) + "°",

        formatNumber(record.eccentricity, 8),

        formatNumber(record.meanMotionRevPerDay, 8)

    ]);

    const cell = createCell("");

    cell.textContent = "";

    const details =
        document.createElement("details");

    details.className = "table-details";

    const summary =
        document.createElement("summary");

    summary.textContent = "상세 보기";

    const pre =
        document.createElement("pre");

    pre.textContent = [

        `승교점 적경: ${record.raanDeg ?? "--"}°`,

        `근지점 편각: ${record.argumentOfPerigeeDeg ?? "--"}°`,

        `평균 근점 이각: ${record.meanAnomalyDeg ?? "--"}°`,

        `BSTAR: ${record.bstar ?? "--"}`,

        `데이터 출처: ${record.sourceName ?? "--"}`,

        `등록 시간 (UTC): ${formatUtc(record.createdAt)}`,

        "",

        "원본 궤도 데이터:",

        record.rawData ?? "--"

    ].join("\n");

    details.append(summary, pre);

    cell.appendChild(details);

    row.appendChild(cell);

    return row;

}


// ============================================
// Initialize Orbital Element Management
// ============================================

orbitFormat.addEventListener(

    "change",

    syncRegistrationForm

);

registrationForm.addEventListener(

    "reset",

    () => queueMicrotask(syncRegistrationForm)

);

searchMode.addEventListener(

    "change",

    syncSearchForm

);

parseOmmButton.addEventListener(

    "click",

    populateOmmFields

);


// ============================================
// Satellite History Link
// ============================================

const linkedNoradId =
    new URLSearchParams(
        window.location.search
    ).get("noradId");

if (linkedNoradId) {

    searchMode.value = "history";

    searchNoradId.value = linkedNoradId;

    document.getElementById("norad-id").value =
        linkedNoradId;

}

syncRegistrationForm();

syncSearchForm();


const controller = new ManagementController({

    columnCount: 9,

    pageSize: 10,

    load: loadOrbitalElements,

    create: data =>
        orbitalElementApi.create(data),

    readFilters,

    readPayload,

    renderRow: renderOrbitalElementRow,

    syncSearchForm,

    afterReset: syncRegistrationForm,

    successMessage: record =>

        `궤도 데이터가 등록되었습니다. `
        + `(ID: ${record.id}, NORAD ID: ${record.noradId})`

});


controller.initialize();