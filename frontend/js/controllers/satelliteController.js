import {
    satelliteApi
} from "../api/orbitApi.js";

import {
    ManagementController
} from "./managementController.js";

import {
    readText,
    validateNoradId,
    singleRecordPage
} from "../models/managementModel.js";

import {
    createCell,
    createRow,
    formatUtc
} from "../views/managementView.js";


// ============================================
// Read Search Filters
// ============================================

function readFilters(formData) {

    const searchType =
        readText(formData, "searchType");

    const keyword =
        readText(formData, "keyword");

    return {

        searchType,

        keyword

    };

}


// ============================================
// Load Satellites
// ============================================

async function loadSatellites(filters, page, size) {

    if (
        filters.searchType === "noradId"
        && filters.keyword
    ) {

        const noradId =
            validateNoradId(filters.keyword);

        try {

            const satellite =
                await satelliteApi.getById(noradId);

            return singleRecordPage(satellite);

        } catch (error) {

            if (error.status === 404) {

                return singleRecordPage(null);

            }

            throw error;

        }

    }

    return satelliteApi.list({

        page,

        size,

        keyword: filters.keyword || undefined

    });

}


// ============================================
// Read Registration Form
// ============================================

function readPayload(formData) {

    const noradId = validateNoradId(

        readText(formData, "noradId")

    );

    const name =
        readText(formData, "name");

    if (!name) {

        throw new Error(
            "위성 이름을 입력해 주세요."
        );

    }

    return {

        noradId,

        name,

        internationalDesignator:

            readText(
                formData,
                "internationalDesignator"
            ) || null

    };

}


// ============================================
// Render Satellite Row
// ============================================

function renderSatelliteRow(satellite) {

    const row = createRow([

        satellite.noradId,

        satellite.name,

        satellite.internationalDesignator,

        formatUtc(satellite.createdAt)

    ]);

    const historyCell = createCell("");

    historyCell.textContent = "";

    const link =
        document.createElement("a");

    link.href =

        "/pages/orbital-elements.html?noradId="
        + encodeURIComponent(
            String(satellite.noradId)
        );

    link.textContent = "궤도 이력 보기";

    historyCell.appendChild(link);

    row.appendChild(historyCell);

    return row;

}


// ============================================
// Initialize Satellite Management
// ============================================

const controller = new ManagementController({

    columnCount: 5,

    pageSize: 10,

    load: loadSatellites,

    create: data =>
        satelliteApi.create(data),

    readFilters,

    readPayload,

    renderRow: renderSatelliteRow,

    successMessage: satellite =>

        `위성이 등록되었습니다. `
        + `${satellite.name} `
        + `(NORAD ID: ${satellite.noradId})`

});


controller.initialize();