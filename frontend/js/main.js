import { CONFIG } from "./config.js";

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

    const controller =
        new AbortController();

    const timeout = setTimeout(

        () => controller.abort(),

        CONFIG.REQUEST_TIMEOUT_MS

    );

    try {

        const response = await fetch(

            `${CONFIG.API_BASE_URL}/system/info`,

            {

                method: "GET",

                headers: {

                    "Accept": "application/json"

                },

                cache: "no-store",

                signal: controller.signal

            }

        );

        if (!response.ok) {

            throw new Error(
                `HTTP Error: ${response.status}`
            );

        }

        const data = await response.json();

        renderSystemInfo(data);

        setConnectionStatus("online");

        console.info(
            "[ORBIT-Lab] Backend connected."
        );

    } catch (error) {

        renderSystemInfo({});

        setConnectionStatus("offline");

        if (error.name === "AbortError") {

            showError(
                "서버 응답 시간이 초과되었습니다."
            );

        } else {

            showError(
                "서버에 연결하지 못했습니다. "
                + "Spring Boot 서버의 실행 상태를 확인해 주세요."
            );

        }

        console.error(
            "[ORBIT-Lab] Backend connection failed.",
            error
        );

    } finally {

        clearTimeout(timeout);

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