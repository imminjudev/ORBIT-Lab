import {
    observationStationApi
} from "../api/orbitApi.js";


// ============================================
// Trajectory Configuration
// ============================================

const MAX_FILE_BYTES = 5 * 1024 * 1024;

const MAX_SAMPLES = 10000;

const MAX_STATIONS = 1000;


// ============================================
// Orbit Visualization Model
// ============================================

export class OrbitVisualizationModel {

    constructor() {

        this.stations = [];

        this.trajectory = null;

    }


    // ========================================
    // Load Observation Stations
    // ========================================

    async loadStations() {

        const stations = [];

        let page = 0;

        while (true) {

            const response =
                await observationStationApi.list({

                    page,

                    size: 100

                });

            if (!Array.isArray(response?.content)) {

                throw new Error(
                    "관측소 응답 형식이 올바르지 않습니다."
                );

            }

            stations.push(...response.content);

            if (
                response.last === true
                || response.content.length === 0
                || page + 1 >= response.totalPages
                || stations.length >= MAX_STATIONS
            ) {

                break;

            }

            page++;

        }

        this.stations =
            stations.slice(0, MAX_STATIONS);

        return this.stations;

    }


    getStation(id) {

        return this.stations.find(

            station =>
                String(station.id) === String(id)

        ) ?? null;

    }


    // ========================================
    // Load Trajectory File
    // ========================================

    async loadTrajectoryFile(file) {

        if (!file) {

            throw new Error(
                "궤적 파일을 선택해 주세요."
            );

        }

        if (file.size > MAX_FILE_BYTES) {

            throw new Error(
                "궤적 파일의 최대 크기는 5MB입니다."
            );

        }

        let data;

        try {

            data = JSON.parse(
                await file.text()
            );

        } catch {

            throw new Error(
                "올바른 JSON 파일이 아닙니다."
            );

        }

        const trajectory =
            this.validateTrajectory(data);

        this.trajectory = trajectory;

        return trajectory;

    }


    // ========================================
    // Validate Trajectory
    // ========================================

    validateTrajectory(data) {

        if (
            !data
            || typeof data !== "object"
            || data.schemaVersion !== "1.0.0"
        ) {

            throw new Error(
                "지원하지 않는 궤적 데이터 형식입니다."
            );

        }

        if (
            data.referenceFrame !== "ECEF"
            || data.positionUnit !== "km"
        ) {

            throw new Error(
                "ECEF 좌표계 및 km 단위의 데이터만 지원합니다."
            );

        }

        if (
            typeof data.satelliteName !== "string"
            || !data.satelliteName.trim()
            || data.satelliteName.length > 150
        ) {

            throw new Error(
                "위성 이름이 올바르지 않습니다."
            );

        }

        if (
            !Number.isSafeInteger(data.noradId)
            || data.noradId <= 0
        ) {

            throw new Error(
                "NORAD ID가 올바르지 않습니다."
            );

        }

        if (
            typeof data.source !== "string"
            || !data.source.trim()
            || data.source.length > 255
        ) {

            throw new Error(
                "궤적 데이터 출처가 올바르지 않습니다."
            );

        }

        if (
            !Array.isArray(data.samples)
            || data.samples.length < 2
            || data.samples.length > MAX_SAMPLES
        ) {

            throw new Error(
                "궤적 샘플은 2개 이상 10000개 이하여야 합니다."
            );

        }

        let previousTime = -Infinity;

        for (const sample of data.samples) {

            if (!sample || typeof sample !== "object") {

                throw new Error(
                    "궤적 샘플 형식이 올바르지 않습니다."
                );

            }

            const utc = sample.timestampUtc;

            if (
                typeof utc !== "string"
                || !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d{1,3})?Z$/.test(utc)
            ) {

                throw new Error(
                    "샘플 시각은 ISO 8601 UTC 형식이어야 합니다."
                );

            }

            const time = Date.parse(utc);

            if (
                !Number.isFinite(time)
                || time <= previousTime
            ) {

                throw new Error(
                    "궤적 샘플의 시각은 오름차순이며 중복되지 않아야 합니다."
                );

            }

            previousTime = time;

            for (const field of ["xKm", "yKm", "zKm"]) {

                if (
                    !Number.isFinite(sample[field])
                    || Math.abs(sample[field]) > 1e9
                ) {

                    throw new Error(
                        `유효하지 않은 위치 좌표입니다: ${field}`
                    );

                }

            }

            const radius = Math.hypot(

                sample.xKm,

                sample.yKm,

                sample.zKm

            );

            if (radius < 1) {

                throw new Error(
                    "지구 중심에 지나치게 가까운 좌표입니다."
                );

            }

        }

        return data;

    }


    clearTrajectory() {

        this.trajectory = null;

    }

}