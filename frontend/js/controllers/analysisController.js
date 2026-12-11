import {
    AnalysisModel
} from "../models/analysisModel.js";

import {
    AnalysisView
} from "../views/analysisView.js";

import {
    formatError
} from "../views/managementView.js";


// ============================================
// Analysis Controller
// ============================================

class AnalysisController {

    constructor() {

        this.model = new AnalysisModel();

        this.view = new AnalysisView();

        this.form = document.getElementById("analysis-form");

        this.formatSelect = document.getElementById("orbit-format");

        this.searchInput = document.getElementById("satellite-search");

        this.targetSelect = document.getElementById("target-select");

        this.stationSelect = document.getElementById("station-select");

        this.loading = true;

        this.submitting = false;

        this.referenceReady = false;

        this.orbitReady = false;

        this.totalElements = 0;
    }


    // ========================================
    // Initialization
    // ========================================

    async initialize() {

        this.bindEvents();

        this.view.renderFov();

        this.view.renderSchedule();

        this.formatSelect.disabled = true;

        try {

            const references =
                await this.model.loadReferenceData();

            this.view.renderReferenceData(this.model);

            this.referenceReady = true;

            await this.loadOrbitalElements();

            if (
                references.targets.totalElements > 1000
                || references.stations.totalElements > 1000
            ) {

                this.view.showMessage(
                    "천체 및 관측소 목록은 각각 최대 1,000개까지 표시합니다."
                );
            }

            console.info(

                "[ORBIT-Lab] Astronomy analysis interface initialized"
            );

        } catch (error) {

            this.view.showLoadError(error);

            this.view.renderTableMessage(
                "데이터를 불러오지 못했습니다. 페이지를 새로고침해 주세요."
            );

        } finally {

            this.loading = false;

            this.formatSelect.disabled = false;

            this.updateSummary();
        }
    }


    // ========================================
    // Load Orbital Elements
    // ========================================

    async loadOrbitalElements() {

        this.loading = true;

        this.orbitReady = false;

        this.formatSelect.disabled = true;

        this.searchInput.disabled = true;

        this.searchInput.value = "";

        this.view.clearLoadError();

        this.view.clearMessage();

        this.model.clearSelection();

        this.view.syncSelection(this.model);

        this.view.renderTableMessage(
            "궤도 데이터를 불러오는 중입니다."
        );

        document.getElementById(
            "orbital-list-information"
        ).textContent = "";

        this.updateSummary();

        try {

            const result =
                await this.model.loadOrbitalElements(
                    this.formatSelect.value
                );

            this.totalElements = result.totalElements;

            this.orbitReady = true;

            this.renderOrbitalElements();

        } catch (error) {

            this.view.showLoadError(error);

            this.view.renderTableMessage(
                "궤도 데이터 조회에 실패했습니다."
            );

            console.error(
                "[ORBIT-Lab] Orbital element load failed",
                error
            );

        } finally {

            this.loading = false;

            this.formatSelect.disabled = false;

            this.searchInput.disabled = !this.orbitReady;

            this.updateSummary();
        }
    }


    renderOrbitalElements() {

        this.view.renderOrbitalElements(

            this.model,

            this.searchInput.value,

            this.totalElements
        );
    }


    // ========================================
    // Update Request Summary
    // ========================================

    updateSummary() {

        const target = this.model.getTarget(
            this.targetSelect.value
        );

        const station = this.model.getStation(
            this.stationSelect.value
        );

        this.view.renderTargetInformation(target);

        this.view.renderStationInformation(station);

        this.view.renderRequestSummary(

            this.model,
            target,
            station
        );

        this.view.setSubmitEnabled(

            !this.loading

            && !this.submitting

            && this.referenceReady

            && this.orbitReady

            && this.model.selectedElements.size > 0

            && target !== null

            && station !== null
        );
    }


    // ========================================
    // Bind Events
    // ========================================

    bindEvents() {

        this.formatSelect.addEventListener(

            "change",

            () => {

                if (!this.loading && !this.submitting) {

                    this.loadOrbitalElements();
                }
            }
        );

        this.searchInput.addEventListener(

            "input",

            () => {

                if (this.orbitReady && !this.loading) {

                    this.renderOrbitalElements();
                }
            }
        );

        document.getElementById(
            "clear-selection"
        ).addEventListener(

            "click",

            () => {

                this.model.clearSelection();

                this.view.syncSelection(this.model);

                this.updateSummary();
            }
        );

        this.view.tableBody.addEventListener(

            "change",

            event => {

                const checkbox = event.target;

                if (!checkbox.matches("input[data-orbit-id]")) {

                    return;
                }

                try {

                    this.model.toggleSelection(

                        checkbox.dataset.orbitId,

                        checkbox.checked
                    );

                } catch (error) {

                    this.view.showMessage(
                        formatError(error),
                        true
                    );
                }

                this.view.syncSelection(this.model);

                this.updateSummary();
            }
        );

        this.targetSelect.addEventListener(

            "change",

            () => this.updateSummary()
        );

        this.stationSelect.addEventListener(

            "change",

            () => this.updateSummary()
        );

        for (const id of [

            "earliest-start",
            "latest-end",
            "exposure-seconds",
            "gap-seconds",
            "exposure-count"

        ]) {

            document.getElementById(id).addEventListener(

                "input",

                () => this.view.renderSchedule()
            );
        }

        document.getElementById(
            "fov-shape"
        ).addEventListener(

            "change",

            () => this.view.renderFov()
        );

        for (const id of [

            "fov-diameter",
            "fov-width",
            "fov-height",
            "position-angle"

        ]) {

            document.getElementById(id).addEventListener(

                "input",

                () => this.view.renderFov()
            );
        }

        this.form.addEventListener(

            "submit",

            event => {

                event.preventDefault();

                this.submit();
            }
        );
    }


    // ========================================
    // Submit Analysis Job
    // ========================================

    async submit() {

        if (
            this.loading
            || this.submitting
            || !this.referenceReady
            || !this.orbitReady
        ) {

            return;
        }

        this.view.clearMessage();

        if (!this.form.reportValidity()) {

            return;
        }

        let request;

        try {

            request = this.model.buildRequest(

                new FormData(this.form)
            );

        } catch (error) {

            this.view.showMessage(
                formatError(error),
                true
            );

            return;
        }

        this.submitting = true;

        this.view.setSubmitting(true);

        try {

            const job = await this.model.submit(request);

            if (
                !job
                || typeof job.id !== "string"
                || !job.id.trim()
            ) {

                this.view.showMessage(

                    "서버 응답에서 작업 ID를 확인하지 못했습니다. "
                    + "작업이 이미 접수되었을 수 있으므로 "
                    + "재요청 전에 분석 작업 목록을 확인해 주세요.",

                    true
                );

                return;
            }

            this.view.renderAcceptedJob(job);

            this.view.showMessage(

                "천문 관측 간섭 분석 요청이 접수되었습니다.\n"

                + "작업 ID: " + job.id + "\n"

                + "분석 작업 실행기가 계산을 수행합니다."
            );

            document.getElementById(
                "accepted-job"
            ).scrollIntoView({

                behavior: "smooth",

                block: "start"
            });

            console.info(

                "[ORBIT-Lab] Astronomy analysis job accepted",

                job.id
            );

        } catch (error) {

            let message = formatError(error);

            if (
                [
                    "REQUEST_TIMEOUT",
                    "NETWORK_ERROR",
                    "INVALID_RESPONSE"
                ].includes(error?.code)

                || error?.status >= 500
            ) {

                message +=

                    "\n요청이 이미 접수되었을 수 있습니다. "

                    + "재요청하기 전에 분석 작업 목록을 확인해 주세요.";
            }

            this.view.showMessage(message, true);

            console.error(

                "[ORBIT-Lab] Astronomy analysis request failed",

                error
            );

        } finally {

            this.submitting = false;

            this.view.setSubmitting(false);

            this.view.syncSelection(this.model);

            this.updateSummary();
        }
    }

}


// ============================================
// Application Entry Point
// ============================================

const controller = new AnalysisController();

controller.initialize();