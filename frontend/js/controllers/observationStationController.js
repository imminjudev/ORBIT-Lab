import {
    observationStationApi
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
// DOM Elements
// ============================================

const searchType =
    document.getElementById("search-type");

const searchKeyword =
    document.getElementById("search-keyword");


// ============================================
// Synchronize Search Form
// ============================================

function syncSearchForm() {

    searchKeyword.placeholder =

        searchType.value === "id"

            ? "관측소 ID를 입력하세요."

            : "관측소 이름을 입력하세요.";

}


// ============================================
// Station ID Validation
// ============================================

function validateStationId(value) {

    if (
        !/^\d+$/.test(value)
        || BigInt(value) < 1n
        || BigInt(value) > 9223372036854775807n
    ) {

        throw new Error(
            "관측소 ID는 유효한 양의 정수여야 합니다."
        );

    }

    return value;

}


// ============================================
// Coordinate Validation
// ============================================

function validateCoordinate(
    value,
    min,
    max,
    label
) {

    if (
        value === null
        || !Number.isFinite(value)
        || value < min
        || value > max
    ) {

        throw new Error(

            `${label}은(는) ${min} 이상 `
            + `${max} 이하이어야 합니다.`

        );

    }

    return value;

}


// ============================================
// Read Search Filters
// ============================================

function readFilters(formData) {

    const type =
        readText(formData, "searchType");

    const keyword =
        readText(formData, "keyword");

    return {

        type,

        keyword

    };

}


// ============================================
// Load Observation Stations
// ============================================

async function loadStations(filters, page, size) {

    // Exact station ID lookup

    if (
        filters.type === "id"
        && filters.keyword
    ) {

        const stationId =
            validateStationId(filters.keyword);

        try {

            const station =
                await observationStationApi.getById(
                    stationId
                );

            return singleRecordPage(station);

        } catch (error) {

            if (error.status === 404) {

                return singleRecordPage(null);

            }

            throw error;

        }

    }


    // Paginated station lookup

    return observationStationApi.list({

        page,

        size,

        keyword:
            filters.keyword || undefined

    });

}


// ============================================
// Read Registration Form
// ============================================

function readPayload(formData) {

    const name =
        readText(formData, "name");

    if (!name || name.length > 150) {

        throw new Error(
            "관측소 이름을 1~150자로 입력해 주세요."
        );

    }

    const latitudeDeg =
        validateCoordinate(

            readNumber(formData, "latitudeDeg"),

            -90,

            90,

            "위도"

        );

    const longitudeDeg =
        validateCoordinate(

            readNumber(formData, "longitudeDeg"),

            -180,

            180,

            "경도"

        );

    const altitudeKm =
        validateCoordinate(

            readNumber(formData, "altitudeKm"),

            -1,

            100,

            "고도"

        );

    return {

        name,

        latitudeDeg,

        longitudeDeg,

        altitudeKm

    };

}


// ============================================
// Altitude Conversion
// ============================================

function altitudeToMeters(altitudeKm) {

    return Number.isFinite(altitudeKm)

        ? altitudeKm * 1000

        : null;

}


// ============================================
// Render Observation Station Row
// ============================================

function renderStationRow(station) {

    return createRow([

        station.id,

        station.name,

        formatNumber(
            station.latitudeDeg,
            6
        ),

        formatNumber(
            station.longitudeDeg,
            6
        ),

        formatNumber(
            station.altitudeKm,
            3
        ),

        formatNumber(
            altitudeToMeters(station.altitudeKm),
            1
        ),

        formatUtc(
            station.createdAt
        )

    ]);

}


// ============================================
// Initialize Search Form
// ============================================

searchType.addEventListener(

    "change",

    syncSearchForm

);

syncSearchForm();


// ============================================
// Initialize Observation Station Management
// ============================================

const controller = new ManagementController({

    columnCount: 7,

    pageSize: 10,

    load: loadStations,

    create: data =>
        observationStationApi.create(data),

    readFilters,

    readPayload,

    renderRow: renderStationRow,

    syncSearchForm,

    successMessage: station =>

        `관측소가 등록되었습니다. `
        + `${station.name} `
        + `(ID: ${station.id})`

});


controller.initialize();