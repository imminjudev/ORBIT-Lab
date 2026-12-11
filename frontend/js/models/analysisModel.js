import {
    orbitalElementApi,
    astronomicalTargetApi,
    observationStationApi,
    analysisApi
} from "../api/orbitApi.js";


// ============================================
// Configuration
// ============================================

const PAGE_SIZE = 100;
const MAX_RECORDS = 1000;
const MAX_SELECTED_SATELLITES = 1000;
const MAX_WINDOW_SECONDS = 7 * 86400;


// ============================================
// Data Loading
// ============================================

async function loadRecords(api, query = {}) {

    const records = [];

    let totalElements = 0;

    for (let page = 0; page < MAX_RECORDS / PAGE_SIZE; page++) {

        const response = await api.list({
            ...query,
            page,
            size: PAGE_SIZE
        });

        if (
            !Array.isArray(response?.content)
            || !Number.isSafeInteger(response.totalElements)
            || !Number.isSafeInteger(response.totalPages)
        ) {
            throw new Error(
                "서버의 데이터 목록 형식이 올바르지 않습니다."
            );
        }

        totalElements = response.totalElements;

        records.push(...response.content);

        if (
            response.last === true
            || response.content.length === 0
            || page + 1 >= response.totalPages
        ) {
            break;
        }
    }

    return {
        records: records.slice(0, MAX_RECORDS),
        totalElements
    };
}


// ============================================
// Input Validation Helpers
// ============================================

function readText(formData, name) {

    return String(formData.get(name) ?? "").trim();
}


function readNumber(
    formData,
    name,
    label,
    min,
    max,
    {
        integer = false,
        exclusiveMin = false,
        exclusiveMax = false
    } = {}
) {

    const text = readText(formData, name);

    const value = Number(text);

    if (
        text === ""
        || !Number.isFinite(value)
        || (integer && !Number.isSafeInteger(value))
        || (exclusiveMin ? value <= min : value < min)
        || (exclusiveMax ? value >= max : value > max)
    ) {
        throw new Error(
            `${label}의 입력 범위를 확인해 주세요.`
        );
    }

    return value;
}


function readUtc(formData, name, label) {

    const value = readText(formData, name);

    const milliseconds = Date.parse(value);

    if (
        !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$/.test(value)
        || !Number.isFinite(milliseconds)
        || new Date(milliseconds).toISOString()
            !== value.replace(/Z$/, ".000Z")
        || Number(value.slice(0, 4)) < 1900
        || Number(value.slice(0, 4)) > 2100
    ) {
        throw new Error(
            `${label}을 올바른 UTC 형식으로 입력해 주세요. `
            + "예: 2026-11-26T10:49:05Z"
        );
    }

    return value;
}


// ============================================
// Analysis Model
// ============================================

export class AnalysisModel {

    constructor() {

        this.orbitalElements = [];
        this.targets = [];
        this.stations = [];

        this.selectedElements = new Map();

        this.orbitFormat = "OMM";
    }


    async loadReferenceData() {

        const [targets, stations] = await Promise.all([

            loadRecords(astronomicalTargetApi),

            loadRecords(observationStationApi)

        ]);

        this.targets = targets.records;

        this.stations = stations.records.filter(

            record => Number.isSafeInteger(record.id)
                && record.id > 0
        );

        return { targets, stations };
    }


    async loadOrbitalElements(format) {

        if (!["OMM", "TLE"].includes(format)) {
            throw new Error("지원하지 않는 궤도 데이터 형식입니다.");
        }

        this.orbitFormat = format;

        this.selectedElements.clear();

        this.orbitalElements = [];

        const result = await loadRecords(
            orbitalElementApi,
            { format }
        );

        this.orbitalElements = result.records.filter(

            record =>
                Number.isSafeInteger(record.id)
                && record.id > 0
                && Number.isSafeInteger(record.noradId)
                && record.noradId > 0
                && record.orbitFormat === format
        );

        return result;
    }


    // ========================================
    // Satellite Selection
    // ========================================

    toggleSelection(id, checked) {

        const record = this.orbitalElements.find(

            item => String(item.id) === String(id)
        );

        if (!record) {
            throw new Error("선택한 궤도 데이터를 찾을 수 없습니다.");
        }

        if (!checked) {

            this.selectedElements.delete(record.id);

            return;
        }

        if (this.selectedElements.has(record.id)) {
            return;
        }

        if (
            this.selectedElements.size
            >= MAX_SELECTED_SATELLITES
        ) {
            throw new Error("최대 1,000개의 위성을 선택할 수 있습니다.");
        }

        if (
            [...this.selectedElements.values()].some(

                item => item.noradId === record.noradId
            )
        ) {
            throw new Error(
                "동일한 위성의 궤도 데이터는 한 개만 선택할 수 있습니다."
            );
        }

        this.selectedElements.set(record.id, record);
    }


    clearSelection() {

        this.selectedElements.clear();
    }


    getFilteredElements(keyword) {

        const normalized = keyword.trim().toLowerCase();

        if (!normalized) {

            return this.orbitalElements;
        }

        return this.orbitalElements.filter(record => {

            const values = [

                record.id,

                record.noradId,

                record.satelliteName

            ];

            return values.some(

                value => String(value ?? "")
                    .toLowerCase()
                    .includes(normalized)
            );
        });
    }


    getTarget(id) {

        return this.targets.find(

            target => target.targetId === id
        ) ?? null;
    }


    getStation(id) {

        return this.stations.find(

            station => String(station.id) === String(id)
        ) ?? null;
    }


    // ========================================
    // Build Analysis Request
    // ========================================

    buildRequest(formData) {

        const selected = [...this.selectedElements.values()];

        if (selected.length === 0) {
            throw new Error("분석 대상 위성을 한 개 이상 선택해 주세요.");
        }

        const target = this.getTarget(
            readText(formData, "targetId")
        );

        const station = this.getStation(
            readText(formData, "observationStationId")
        );

        if (!target || !station) {
            throw new Error("관측 대상 천체와 관측소를 선택해 주세요.");
        }

        const earliestStartUtc = readUtc(
            formData,
            "earliestStartUtc",
            "관측 시작 시각"
        );

        const latestEndUtc = readUtc(
            formData,
            "latestEndUtc",
            "관측 종료 시각"
        );

        const windowSeconds = (
            Date.parse(latestEndUtc)
            - Date.parse(earliestStartUtc)
        ) / 1000;

        if (
            windowSeconds <= 0
            || windowSeconds > MAX_WINDOW_SECONDS
        ) {
            throw new Error(
                "관측 탐색 범위는 0초 초과 7일 이하여야 합니다."
            );
        }

        const exposureSeconds = readNumber(
            formData,
            "exposureSeconds",
            "노출 시간",
            0.001,
            86400
        );

        const gapSeconds = readNumber(
            formData,
            "gapSeconds",
            "노출 간격",
            0,
            86400
        );

        const exposureCount = readNumber(
            formData,
            "exposureCount",
            "노출 횟수",
            1,
            1000,
            { integer: true }
        );

        const sessionSeconds =
            exposureSeconds * exposureCount
            + gapSeconds * (exposureCount - 1);

        if (sessionSeconds > windowSeconds + 1e-9) {

            throw new Error(
                "전체 관측 소요 시간이 탐색 범위를 초과합니다."
            );
        }


        // ====================================
        // Field of View
        // ====================================

        const fovShape = readText(formData, "fovShape");

        if (!["circular", "rectangular"].includes(fovShape)) {

            throw new Error("지원하지 않는 시야 형태입니다.");
        }

        const dimensionOptions = {
            exclusiveMin: true,
            exclusiveMax: true
        };

        const diameterArcmin = fovShape === "circular"

            ? readNumber(
                formData,
                "diameterArcmin",
                "시야 직경",
                0,
                10800,
                dimensionOptions
            )

            : null;

        const widthArcmin = fovShape === "rectangular"

            ? readNumber(
                formData,
                "widthArcmin",
                "시야 너비",
                0,
                10800,
                dimensionOptions
            )

            : null;

        const heightArcmin = fovShape === "rectangular"

            ? readNumber(
                formData,
                "heightArcmin",
                "시야 높이",
                0,
                10800,
                dimensionOptions
            )

            : null;

        const positionAngleDeg = readNumber(
            formData,
            "positionAngleDeg",
            "위치각",
            0,
            360,
            { exclusiveMax: true }
        );


        // ====================================
        // Photometric Properties
        // ====================================

        const satelliteAreaM2 = readNumber(
            formData,
            "satelliteAreaM2",
            "위성 반사 면적",
            0,
            100000,
            { exclusiveMin: true }
        );

        const reflectance = readNumber(
            formData,
            "reflectance",
            "반사율",
            0,
            1
        );

        const limitingMagnitude = readNumber(
            formData,
            "limitingMagnitude",
            "한계 등급",
            -30,
            40
        );


        // ====================================
        // Optimization Settings
        // ====================================

        const objective = readText(formData, "objective");

        const strategy = readText(formData, "strategy");

        if (![
            "geometric",
            "brightness",
            "balanced"
        ].includes(objective)) {

            throw new Error("지원하지 않는 최적화 목표입니다.");
        }

        if (!["exhaustive", "greedy"].includes(strategy)) {

            throw new Error("지원하지 않는 탐색 알고리즘입니다.");
        }

        const searchStepSeconds = readNumber(
            formData,
            "searchStepSeconds",
            "일정 탐색 간격",
            0.001,
            3600
        );

        const visibilityStepSeconds = readNumber(
            formData,
            "visibilityStepSeconds",
            "관측 가능성 검사 간격",
            0.001,
            3600
        );

        const crossingStepSeconds = readNumber(
            formData,
            "crossingStepSeconds",
            "시야 교차 검사 간격",
            0.001,
            3600
        );

        const brightnessStepSeconds = readNumber(
            formData,
            "brightnessStepSeconds",
            "밝기 검사 간격",
            0.001,
            3600
        );

        const maxCandidates = readNumber(
            formData,
            "maxCandidates",
            "최대 후보 일정 수",
            1,
            10000,
            { integer: true }
        );


        // ====================================
        // API Request DTO
        // ====================================

        return {

            orbitalElementIds: selected.map(record => record.id),

            targetId: target.targetId,

            observationStationId: station.id,

            earliestStartUtc,

            latestEndUtc,

            exposureSeconds,

            gapSeconds,

            exposureCount,

            fovShape,

            diameterArcmin,

            widthArcmin,

            heightArcmin,

            positionAngleDeg,

            satelliteAreaM2,

            reflectance,

            objective,

            strategy,

            searchStepSeconds,

            visibilityStepSeconds,

            crossingStepSeconds,

            brightnessStepSeconds,

            requireDarkSky: formData.has("requireDarkSky"),

            limitingMagnitude,

            maxCandidates

        };
    }


    // ========================================
    // Submit Analysis Job
    // ========================================

    async submit(request) {

        return analysisApi.submitAstronomyJob(request);
    }

}