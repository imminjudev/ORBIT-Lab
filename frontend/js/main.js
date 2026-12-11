import { CONFIG } from "./config.js";
import { ApiError } from "./api/ApiError.js";
import { systemApi } from "./api/orbitApi.js";

import {
    initializeLayout,
    setConnectionStatus
} from "./views/layoutView.js";

import {
    initializeResponsiveLayout,
    initializeConnectionNotice,
    initializeTableAccessibility,
    showConnectionNotice,
    hideConnectionNotice,
    setConnectionRetryLoading
} from "./views/responsiveView.js";

import {
    DashboardController
} from "./controllers/dashboardController.js";

const CONNECTION_INTERVAL_MS = 15000;

let dashboardController = null;
let refreshing = false;
let connectionRequest = null;
let connectionStatus = null;
let hasSystemInformation = false;

function setText(id, value) {
    const element = document.getElementById(id);

    if (element) {
        element.textContent = value ?? "--";
    }
}

function updateConnectionStatus(status) {
    if (connectionStatus === status) return;

    connectionStatus = status;
    setConnectionStatus(status);
}

function formatError(error) {
    if (!(error instanceof ApiError)) {
        return "시스템 정보를 불러오지 못했습니다.";
    }

    let message = error.message;

    if (error.isNetworkError()) {
        message += " 서버 실행 상태와 네트워크 연결을 확인해 주세요.";
    } else if (error.isTimeout()) {
        message += " 서버 응답을 기다린 후 다시 연결해 주세요.";
    }

    if (error.requestId) {
        message += `\n요청 ID: ${error.requestId}`;
    }

    return message;
}

function translateStatus(status) {
    const statusMap = {
        RUNNING: "실행 중",
        UP: "정상",
        DOWN: "중단",
        STOPPED: "정지",
        UNKNOWN: "알 수 없음"
    };

    return statusMap[status] ?? status ?? "--";
}

function renderSystemInfo(data) {
    setText("application-name", data.applicationName);
    setText("backend-version", data.backendVersion);
    setText("backend-status", translateStatus(data.status));
    setText("java-version", data.javaVersion);
    setText("server-time", data.timestamp);
}

async function performConnectionCheck() {
    setConnectionRetryLoading(true);

    if (connectionStatus !== "online") {
        updateConnectionStatus("connecting");
    }

    try {
        const data = await systemApi.getInfo();

        if (!data || typeof data !== "object") {
            throw new Error("잘못된 시스템 응답입니다.");
        }

        renderSystemInfo(data);

        hasSystemInformation = true;

        updateConnectionStatus("online");
        hideConnectionNotice();

        return true;
    } catch (error) {
        updateConnectionStatus("offline");

        let message = formatError(error);

        if (hasSystemInformation) {
            message += "\n표시된 시스템 정보는 마지막 정상 조회 기준입니다.";
        }

        showConnectionNotice(message);

        console.warn(
            "[ORBIT-Lab] 시스템 정보 조회 실패",
            error
        );

        return false;
    } finally {
        setConnectionRetryLoading(false);
    }
}

function checkConnection() {
    if (connectionRequest) {
        return connectionRequest;
    }

    connectionRequest = performConnectionCheck()
        .finally(() => {
            connectionRequest = null;
        });

    return connectionRequest;
}

async function refreshApplication() {
    if (refreshing) return;

    refreshing = true;

    const refreshButton = dashboardController
        ? document.getElementById("refresh-button")
        : null;

    if (refreshButton) {
        refreshButton.disabled = true;
    }

    try {
        const tasks = [checkConnection()];

        if (dashboardController) {
            tasks.push(dashboardController.refresh());
        }

        await Promise.allSettled(tasks);
    } catch (error) {
        console.error(
            "[ORBIT-Lab] 대시보드 갱신 실패",
            error
        );
    } finally {
        refreshing = false;

        if (refreshButton) {
            refreshButton.disabled = false;
        }
    }
}

function initializeConnectionMonitoring() {
    window.setInterval(() => {
        if (!document.hidden) {
            checkConnection();
        }
    }, CONNECTION_INTERVAL_MS);

    window.addEventListener("online", () => {
        checkConnection();
    });

    window.addEventListener("offline", () => {
        checkConnection();
    });

    document.addEventListener("visibilitychange", () => {
        if (!document.hidden) {
            checkConnection();
        }
    });
}

function initializeApplication() {
    initializeLayout();

    initializeResponsiveLayout();
    initializeTableAccessibility();

    initializeConnectionNotice(() => {
        checkConnection();
    });

    const dashboard = document.getElementById("dashboard");

    if (dashboard) {
        dashboardController = new DashboardController();

        const refreshButton =
            document.getElementById("refresh-button");

        refreshButton?.addEventListener(
            "click",
            refreshApplication
        );
    }

    initializeConnectionMonitoring();
    refreshApplication();

    console.info(
        `[ORBIT-Lab] Frontend ${CONFIG.FRONTEND_VERSION}`
    );
}

initializeApplication();