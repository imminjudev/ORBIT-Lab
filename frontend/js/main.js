import { CONFIG } from "./config.js";

import { ApiError } from "./api/ApiError.js";

import { systemApi } from "./api/orbitApi.js";

import {

    initializeLayout,

    setConnectionStatus

} from "./views/layoutView.js";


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
        document.getElementById(
            "error-message"
        );

    if (element) {

        element.textContent = message;

        element.hidden = false;

    }

}


function clearError() {

    const element =
        document.getElementById(
            "error-message"
        );

    if (element) {

        element.textContent = "";

        element.hidden = true;

    }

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
// Format API Error
// ============================================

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
// Load System Information
// ============================================

async function loadSystemInfo() {

    const refreshButton =
        document.getElementById(
            "refresh-button"
        );

    if (refreshButton) {

        refreshButton.disabled = true;

    }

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

            {

                name: error.name,

                message: error.message,

                status: error.status,

                code: error.code,

                requestId: error.requestId

            }

        );

    } finally {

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

    const refreshButton =
        document.getElementById(
            "refresh-button"
        );

    if (refreshButton) {

        refreshButton.addEventListener(

            "click",

            loadSystemInfo

        );

    }

    loadSystemInfo();

    console.info(
        `[ORBIT-Lab] Frontend ${CONFIG.FRONTEND_VERSION}`
    );

}


initializeApplication();