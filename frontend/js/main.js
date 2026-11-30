import { CONFIG } from "./config.js";

import { ApiError } from "./api/ApiError.js";

import { systemApi } from "./api/orbitApi.js";

import {
    initializeLayout,
    setConnectionStatus
} from "./views/layoutView.js";

import {
    DashboardController
} from "./controllers/dashboardController.js";


// ============================================
// Application State
// ============================================

let dashboardController = null;

let refreshing = false;


// ============================================
// DOM Helper
// ============================================

function setText(id, value) {

    const element =
        document.getElementById(id);

    if (element) {

        element.textContent =
            value ?? "--";

    }

}


// ============================================
// Error Handling
// ============================================

function showError(message) {

    const element =
        document.getElementById("error-message");

    if (element) {

        element.textContent = message;

        element.hidden = false;

    }

}


function clearError() {

    const element =
        document.getElementById("error-message");

    if (element) {

        element.textContent = "";

        element.hidden = true;

    }

}


function formatError(error) {

    if (!(error instanceof ApiError)) {

        return "시스템 정보를 불러오지 못했습니다.";

    }

    let message = error.message;

    if (error.requestId) {

        message +=
            ` (요청 ID: ${error.requestId})`;

    }

    return message;

}


// ============================================
// Status Translation
// ============================================

function translateStatus(status) {

    const statusMap = {

        RUNNING: "실행 중",

        UP: "정상",

        DOWN: "중단",

        STOPPED: "정지",

        UNKNOWN: "알 수 없음"

    };

    return statusMap[status]
        ?? status
        ?? "--";

}


// ============================================
// Render System Information
// ============================================

function renderSystemInfo(data) {

    setText(
        "application-name",
        data.applicationName
    );

    setText(
        "backend-version",
        data.backendVersion
    );

    setText(
        "backend-status",
        translateStatus(data.status)
    );

    setText(
        "java-version",
        data.javaVersion
    );

    setText(
        "server-time",
        data.timestamp
    );

}


// ============================================
// Load System Information
// ============================================

async function loadSystemInfo() {

    setConnectionStatus("connecting");

    clearError();

    try {

        const data =
            await systemApi.getInfo();

        renderSystemInfo(data);

        setConnectionStatus("online");

        console.info(
            "[ORBIT-Lab] 서버 연결 정상"
        );

    } catch (error) {

        renderSystemInfo({});

        setConnectionStatus("offline");

        showError(
            formatError(error)
        );

        console.error(

            "[ORBIT-Lab] 시스템 정보 조회 실패",

            error

        );

    }

}


// ============================================
// Refresh Application
// ============================================

async function refreshApplication() {

    if (refreshing) {

        return;

    }

    refreshing = true;

    const refreshButton =
        document.getElementById("refresh-button");

    if (refreshButton) {

        refreshButton.disabled = true;

    }

    try {

        const tasks = [

            loadSystemInfo()

        ];

        if (dashboardController) {

            tasks.push(

                dashboardController.refresh()

            );

        }

        await Promise.allSettled(tasks);

    } finally {

        refreshing = false;

        if (refreshButton) {

            refreshButton.disabled = false;

        }

    }

}


// ============================================
// Application Initialization
// ============================================

function initializeApplication() {

    initializeLayout();

    const dashboard =
        document.getElementById("dashboard");

    if (dashboard) {

        dashboardController =
            new DashboardController();

    }

    const refreshButton =
        document.getElementById("refresh-button");

    if (refreshButton) {

        refreshButton.addEventListener(

            "click",

            refreshApplication

        );

    }

    refreshApplication();

    console.info(

        `[ORBIT-Lab] Frontend ${CONFIG.FRONTEND_VERSION}`

    );

}


initializeApplication();