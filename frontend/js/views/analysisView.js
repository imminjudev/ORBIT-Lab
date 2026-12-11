import {
    createRow,
    createCell,
    formatUtc,
    formatError
} from "./managementView.js";


// ============================================
// DOM Helpers
// ============================================

function element(id) {

    return document.getElementById(id);
}


function setText(id, value) {

    element(id).textContent = String(value ?? "--");
}


function numberText(value, digits = 3) {

    return Number.isFinite(value)

        ? value.toLocaleString("ko-KR", {
            maximumFractionDigits: digits
        })

        : "--";
}


function createOption(value, text) {

    const option = document.createElement("option");

    option.value = String(value);

    option.textContent = text;

    return option;
}


function inputNumber(id) {

    const value = element(id).value.trim();

    return value === "" ? NaN : Number(value);
}


// ============================================
// Analysis View
// ============================================

export class AnalysisView {

    constructor() {

        this.form = element("analysis-form");

        this.tableBody = element("orbital-element-body");

        this.submitButton = element("submit-analysis");

        this.disabledStates = new Map();
    }


    // ========================================
    // Load State
    // ========================================

    showLoadError(error) {

        setText("analysis-load-error", formatError(error));

        element("analysis-load-error").hidden = false;
    }


    clearLoadError() {

        element("analysis-load-error").hidden = true;
    }


    renderTableMessage(message) {

        const row = document.createElement("tr");

        const cell = createCell(message);

        cell.colSpan = 5;

        cell.className = "table-empty";

        row.appendChild(cell);

        this.tableBody.replaceChildren(row);
    }


    // ========================================
    // Reference Data
    // ========================================

    renderReferenceData(model) {

        const targetSelect = element("target-select");

        const stationSelect = element("station-select");

        targetSelect.replaceChildren(

            createOption("", "천체를 선택하세요.")
        );

        stationSelect.replaceChildren(

            createOption("", "관측소를 선택하세요.")
        );

        for (const target of model.targets) {

            targetSelect.appendChild(

                createOption(
                    target.targetId,
                    `${target.name} (${target.targetId})`
                )
            );
        }

        for (const station of model.stations) {

            stationSelect.appendChild(

                createOption(
                    station.id,
                    `${station.name} (#${station.id})`
                )
            );
        }

        targetSelect.disabled = model.targets.length === 0;

        stationSelect.disabled = model.stations.length === 0;
    }


    renderTargetInformation(target) {

        setText(

            "target-information",

            target

                ? `적경: ${numberText(target.rightAscensionDeg, 6)}°`
                    + ` / 적위: ${numberText(target.declinationDeg, 6)}°`

                : "천체의 적경 및 적위가 표시됩니다."
        );
    }


    renderStationInformation(station) {

        setText(

            "station-information",

            station

                ? `위도: ${numberText(station.latitudeDeg, 6)}°`
                    + ` / 경도: ${numberText(station.longitudeDeg, 6)}°`
                    + ` / 고도: ${numberText(station.altitudeKm)}km`

                : "관측소 좌표가 표시됩니다."
        );
    }


    // ========================================
    // Orbital Element Selection
    // ========================================

    renderOrbitalElements(model, keyword, totalElements) {

        const records = model.getFilteredElements(keyword);

        const fragment = document.createDocumentFragment();

        for (const record of records) {

            const row = createRow([

                record.id,

                record.noradId,

                record.satelliteName,

                formatUtc(record.epochUtc)

            ]);

            const cell = document.createElement("td");

            const checkbox = document.createElement("input");

            checkbox.type = "checkbox";

            checkbox.dataset.orbitId = String(record.id);

            checkbox.dataset.noradId = String(record.noradId);

            checkbox.setAttribute(

                "aria-label",

                `${record.satelliteName} 궤도 데이터 ${record.id} 선택`
            );

            cell.appendChild(checkbox);

            row.prepend(cell);

            fragment.appendChild(row);
        }

        this.tableBody.replaceChildren(fragment);

        if (records.length === 0) {

            this.renderTableMessage(
                "조회된 궤도 데이터가 없습니다."
            );
        }

        setText(

            "orbital-list-information",

            `서버 전체 ${totalElements.toLocaleString("ko-KR")}개`
            + ` / 불러온 데이터 ${model.orbitalElements.length.toLocaleString("ko-KR")}개`
            + ` / 검색 결과 ${records.length.toLocaleString("ko-KR")}개`

            + (totalElements > 1000

                ? " · 최대 1,000개까지 불러옵니다."

                : "")
        );

        this.syncSelection(model);
    }


    syncSelection(model) {

        const selectedNoradIds = new Set(

            [...model.selectedElements.values()]
                .map(record => String(record.noradId))
        );

        const checkboxes = this.tableBody.querySelectorAll(

            "input[data-orbit-id]"
        );

        for (const checkbox of checkboxes) {

            const selected = model.selectedElements.has(

                Number(checkbox.dataset.orbitId)
            );

            checkbox.checked = selected;

            checkbox.disabled =
                !selected
                && selectedNoradIds.has(checkbox.dataset.noradId);

            checkbox.closest("tr").classList.toggle(

                "selected",
                selected
            );
        }

        setText(

            "selected-count",

            `선택된 위성: ${model.selectedElements.size.toLocaleString("ko-KR")}개`
        );
    }


    // ========================================
    // Observation Schedule Preview
    // ========================================

    renderSchedule() {

        const start = Date.parse(element("earliest-start").value);

        const end = Date.parse(element("latest-end").value);

        const exposure = inputNumber("exposure-seconds");

        const gap = inputNumber("gap-seconds");

        const count = inputNumber("exposure-count");

        const validParameters =
            Number.isFinite(exposure)
            && exposure > 0
            && Number.isFinite(gap)
            && gap >= 0
            && Number.isSafeInteger(count)
            && count > 0;

        const windowSeconds = (end - start) / 1000;

        const totalExposure = validParameters

            ? exposure * count

            : NaN;

        const sessionSeconds = validParameters

            ? totalExposure + gap * (count - 1)

            : NaN;

        const delaySeconds = windowSeconds - sessionSeconds;

        setText(
            "window-duration",
            `${numberText(windowSeconds)} 초`
        );

        setText(
            "total-exposure",
            `${numberText(totalExposure)} 초`
        );

        setText(
            "session-duration",
            `${numberText(sessionSeconds)} 초`
        );

        setText(
            "available-delay",
            `${numberText(delaySeconds)} 초`
        );

        element("available-delay").classList.toggle(

            "invalid",

            Number.isFinite(delaySeconds) && delaySeconds < 0
        );
    }


    // ========================================
    // Field of View Preview
    // ========================================

    setFieldState(fieldId, inputId, enabled) {

        element(fieldId).hidden = !enabled;

        element(inputId).disabled = !enabled;

        element(inputId).required = enabled;
    }


    renderFov() {

        const circular = element("fov-shape").value === "circular";

        this.setFieldState(
            "diameter-field",
            "fov-diameter",
            circular
        );

        this.setFieldState(
            "width-field",
            "fov-width",
            !circular
        );

        this.setFieldState(
            "height-field",
            "fov-height",
            !circular
        );

        element("circular-preview").style.display =
            circular ? "" : "none";

        const rectangle = element("rectangular-preview");

        rectangle.style.display =
            circular ? "none" : "";

        if (circular) {

            const diameter = inputNumber("fov-diameter");

            setText(

                "fov-preview-label",

                `원형 · 직경 ${numberText(diameter)}′`
            );

            return;
        }

        const width = inputNumber("fov-width");

        const height = inputNumber("fov-height");

        const angle = inputNumber("position-angle");

        if (
            Number.isFinite(width)
            && Number.isFinite(height)
            && width > 0
            && height > 0
        ) {

            const scale = 120 / Math.max(width, height);

            const displayWidth = width * scale;

            const displayHeight = height * scale;

            rectangle.setAttribute("width", displayWidth);

            rectangle.setAttribute("height", displayHeight);

            rectangle.setAttribute("x", 120 - displayWidth / 2);

            rectangle.setAttribute("y", 90 - displayHeight / 2);

            rectangle.setAttribute(

                "transform",

                `rotate(${Number.isFinite(angle) ? angle : 0} 120 90)`
            );
        }

        setText(

            "fov-preview-label",

            `직사각형 · ${numberText(width)}′ × ${numberText(height)}′`
        );
    }


    // ========================================
    // Submission
    // ========================================

    setSubmitEnabled(enabled) {

        this.submitButton.disabled = !enabled;
    }


    setSubmitting(submitting) {

        if (submitting) {

            this.disabledStates.clear();

            const controls = this.form.querySelectorAll(

                "input, select, button"
            );

            for (const control of controls) {

                this.disabledStates.set(
                    control,
                    control.disabled
                );

                control.disabled = true;
            }

        } else {

            for (const [control, disabled] of this.disabledStates) {

                control.disabled = disabled;
            }

            this.disabledStates.clear();
        }

        this.form.setAttribute(

            "aria-busy",
            String(submitting)
        );

        this.submitButton.textContent = submitting

            ? "분석 요청을 전송하는 중..."

            : "천문 관측 간섭 분석 실행";
    }


    renderRequestSummary(model, target, station) {

        setText(

            "request-summary",

            `분석 위성: ${model.selectedElements.size}개`

            + ` / 궤도 형식: ${model.orbitFormat}`

            + ` / 천체: ${target?.name ?? "미선택"}`

            + ` / 관측소: ${station?.name ?? "미선택"}`
        );
    }


    showMessage(message, error = false) {

        const target = element("analysis-message");

        target.textContent = message;

        target.classList.toggle("error", error);

        target.hidden = false;
    }


    clearMessage() {

        element("analysis-message").hidden = true;
    }


    renderAcceptedJob(job) {

        const statuses = {

            PENDING: "대기 중",

            RUNNING: "실행 중",

            COMPLETED: "완료",

            FAILED: "실패",

            CANCELLED: "취소"

        };

        setText("accepted-job-id", job.id);

        setText(
            "accepted-job-status",
            statuses[job.status] ?? job.status
        );

        setText(
            "accepted-job-created",
            formatUtc(job.createdAt)
        );

        element("accepted-job").hidden = false;
    }

}


function appendJobMonitoringLink(container, jobId) {
    if (!jobId) return;

    const link = document.createElement("a");

    link.href = `/pages/jobs.html?jobId=${encodeURIComponent(jobId)}`;
    link.textContent = "분석 작업 모니터링";
    link.style.display = "inline-block";
    link.style.marginTop = "16px";
    link.style.color = "#2563eb";
    link.style.fontWeight = "600";

    container.appendChild(link);
}
