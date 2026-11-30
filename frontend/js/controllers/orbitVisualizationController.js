import {
    OrbitVisualizationModel
} from "../models/orbitVisualizationModel.js";

import {
    GlobeViewer
} from "../visualization/globeViewer.js";

import {
    formatError
} from "../views/managementView.js";

import {
    initializeTrajectoryRequest
} from "./trajectoryRequestController.js";


// ============================================
// Application Components
// ============================================

const model =
    new OrbitVisualizationModel();

const globe =
    new GlobeViewer("cesium-container");


// ============================================
// DOM Helpers
// ============================================

function element(id) {

    return document.getElementById(id);

}


function setText(id, value) {

    const target = element(id);

    const text = String(value ?? "--");

    if (target.textContent !== text) {

        target.textContent = text;

    }

}


function formatNumber(value, digits = 4, unit = "") {

    return Number.isFinite(value)

        ? `${value.toFixed(digits)}${unit}`

        : "--";

}


function showError(error) {

    setText(

        "visualization-error",

        formatError(error)

    );

    element("visualization-error").hidden =
        false;

    console.error(

        "[ORBIT-Lab] 시각화 오류",

        error

    );

}


function clearError() {

    element("visualization-error").hidden =
        true;

}


// ============================================
// Playback Control State
// ============================================

function setTrajectoryControls(enabled) {

    const buttons = [

        "play-button",

        "pause-button",

        "restart-button",

        "clear-trajectory"

    ];

    for (const id of buttons) {

        element(id).disabled = !enabled;

    }

}


// ============================================
// Render Station Information
// ============================================

function renderStationInformation() {

    const station = model.getStation(

        element("station-select").value

    );

    element("focus-station").disabled =
        station === null;

    setText(

        "station-latitude",

        formatNumber(station?.latitudeDeg, 6, "°")

    );

    setText(

        "station-longitude",

        formatNumber(station?.longitudeDeg, 6, "°")

    );

    setText(

        "station-altitude",

        formatNumber(station?.altitudeKm, 3, " km")

    );

}


// ============================================
// Load Observation Stations
// ============================================

async function loadStations() {

    const select = element("station-select");

    select.disabled = true;

    try {

        const stations =
            await model.loadStations();

        select.replaceChildren();

        const placeholder =
            document.createElement("option");

        placeholder.value = "";

        placeholder.textContent =

            stations.length > 0

                ? "관측소를 선택하세요."

                : "등록된 관측소가 없습니다.";

        select.appendChild(placeholder);

        for (const station of stations) {

            const option =
                document.createElement("option");

            option.value =
                String(station.id);

            option.textContent =
                station.name;

            select.appendChild(option);

        }

        globe.renderStations(stations);

        select.disabled =
            stations.length === 0;

        if (stations.length > 0) {

            select.value =
                String(stations[0].id);

        }

        renderStationInformation();

    } catch (error) {

        select.replaceChildren();

        const option =
            document.createElement("option");

        option.textContent =
            "관측소 조회 실패";

        select.appendChild(option);

        showError(error);

    }

}


// ============================================
// Render Trajectory Information
// ============================================

function renderTrajectoryInformation(trajectory) {

    setText(

        "satellite-name",

        trajectory?.satelliteName

    );

    setText(

        "satellite-norad",

        trajectory?.noradId

    );

    setText(

        "sample-count",

        trajectory?.samples.length

    );

    setText(

        "reference-frame",

        trajectory?.referenceFrame

    );

    setText(

        "trajectory-source",

        trajectory?.source

    );

}


// ============================================
// Render Current Satellite State
// ============================================

function renderSatelliteState(state) {

    setText(

        "simulation-time",

        state?.timestampUtc

    );

    setText(

        "satellite-latitude",

        formatNumber(state?.latitudeDeg, 4, "°")

    );

    setText(

        "satellite-longitude",

        formatNumber(state?.longitudeDeg, 4, "°")

    );

    setText(

        "satellite-altitude",

        formatNumber(state?.altitudeKm, 3, " km")

    );

    setText(

        "position-x",

        formatNumber(state?.xKm, 3, " km")

    );

    setText(

        "position-y",

        formatNumber(state?.yKm, 3, " km")

    );

    setText(

        "position-z",

        formatNumber(state?.zKm, 3, " km")

    );

}

// ============================================
// Apply Trajectory
// ============================================

function applyTrajectory(data) {

    const trajectory =
        model.validateTrajectory(data);

    globe.renderTrajectory(trajectory);

    model.trajectory = trajectory;

    globe.setSpeed(

        Number(
            element("playback-speed").value
        )

    );

    renderTrajectoryInformation(trajectory);

    renderSatelliteState(
        globe.getCurrentState()
    );

    setTrajectoryControls(true);

}

// ============================================
// Import Trajectory
// ============================================

async function importTrajectory() {

    const input = element("trajectory-file");

    const file = input.files[0];

    if (!file) {

        return;

    }

    input.disabled = true;

    clearError();

    try {

        const trajectory =
            await model.loadTrajectoryFile(file);

        applyTrajectory(trajectory);

        console.info(

            "[ORBIT-Lab] 궤적 데이터 로드 완료",

            trajectory.samples.length

        );

    } catch (error) {

        showError(error);

    } finally {

        input.value = "";

        input.disabled = false;

    }

}

// ============================================
// Remove Trajectory
// ============================================

function clearTrajectory() {

    globe.clearTrajectory();

    model.clearTrajectory();

    renderTrajectoryInformation(null);

    renderSatelliteState(null);

    setTrajectoryControls(false);

}


// ============================================
// Event Binding
// ============================================

function bindEvents() {

    element("reset-camera").addEventListener(

        "click",

        () => globe.resetCamera()

    );

    element("station-select").addEventListener(

        "change",

        renderStationInformation

    );

    element("focus-station").addEventListener(

        "click",

        () => {

            const station = model.getStation(

                element("station-select").value

            );

            if (station) {

                globe.focusStation(station);

            }

        }

    );

    element("trajectory-file").addEventListener(

        "change",

        importTrajectory

    );

    element("clear-trajectory").addEventListener(

        "click",

        clearTrajectory

    );

    element("play-button").addEventListener(

        "click",

        () => globe.play()

    );

    element("pause-button").addEventListener(

        "click",

        () => globe.pause()

    );

    element("restart-button").addEventListener(

        "click",

        () => globe.restart()

    );

    element("playback-speed").addEventListener(

        "change",

        event => {

            globe.setSpeed(
                Number(event.target.value)
            );

        }

    );

}


// ============================================
// Initialize Visualization
// ============================================

async function initialize() {

    try {

        await globe.initialize();

        bindEvents();

        globe.onTick(
            renderSatelliteState
        );

        element("reset-camera").disabled = false;

        element("trajectory-file").disabled = false;

        await Promise.all([

            loadStations(),

            initializeTrajectoryRequest({

                applyTrajectory

            })

        ]);

        console.info(

            "[ORBIT-Lab] CesiumJS 초기화 완료"

        );

    } catch (error) {

        globe.destroy();

        showError(error);

    }

}

initialize();