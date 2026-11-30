import {
    satelliteApi,
    orbitalElementApi,
    trajectoryApi
} from "../api/orbitApi.js";

import {
    formatError
} from "../views/managementView.js";


// ============================================
// Native Trajectory Request Controller
// ============================================

export async function initializeTrajectoryRequest({

    applyTrajectory

}) {

    const form =
        document.getElementById("trajectory-request-form");

    const satelliteSelect =
        document.getElementById("orbit-satellite-select");

    const elementSelect =
        document.getElementById("orbit-element-select");

    const startInput =
        document.getElementById("trajectory-start");

    const durationSelect =
        document.getElementById("trajectory-duration");

    const stepSelect =
        document.getElementById("trajectory-step");

    const generateButton =
        document.getElementById("generate-trajectory");

    const message =
        document.getElementById("trajectory-request-message");

    const epochInformation =
        document.getElementById("orbital-epoch-information");

    const sampleEstimate =
        document.getElementById("trajectory-sample-estimate");

    const fileInput =
        document.getElementById("trajectory-file");

    let orbitalElements = [];

    let loading = false;

    let generating = false;

    let requestSequence = 0;


    // ========================================
    // Feedback
    // ========================================

    function showMessage(text, error = false) {

        message.textContent = text;

        message.classList.toggle("error", error);

        message.hidden = false;

    }


    function clearMessage() {

        message.hidden = true;

        message.textContent = "";

    }


    // ========================================
    // Select Option Helper
    // ========================================

    function createOption(value, text) {

        const option =
            document.createElement("option");

        option.value = String(value);

        option.textContent = text;

        return option;

    }


    function selectedElement() {

        return orbitalElements.find(

            record =>
                String(record.id) === elementSelect.value

        ) ?? null;

    }


    // ========================================
    // Sample Count
    // ========================================

    function getSampleCount() {

        const duration =
            Number(durationSelect.value);

        const step =
            Number(stepSelect.value);

        return Math.ceil(duration / step) + 1;

    }


    function updateControls() {

        const count = getSampleCount();

        sampleEstimate.textContent =

            `예상 샘플 수: ${count.toLocaleString("ko-KR")}개`

            + (count > 10000

                ? " (최대 샘플 수 초과)"

                : "");

        generateButton.disabled =

            generating

            || loading

            || selectedElement() === null

            || count > 10000;

        elementSelect.disabled =

            generating

            || loading

            || orbitalElements.length === 0;

    }


    // ========================================
    // Load Satellites
    // ========================================

    async function loadSatellites() {

        satelliteSelect.disabled = true;

        try {

            const satellites = [];

            let page = 0;

            while (satellites.length < 1000) {

                const response =
                    await satelliteApi.list({

                        page,

                        size: 100

                    });

                if (!Array.isArray(response?.content)) {

                    throw new Error(
                        "위성 목록 응답 형식이 올바르지 않습니다."
                    );

                }

                satellites.push(...response.content);

                if (
                    response.last === true
                    || response.content.length === 0
                    || page + 1 >= response.totalPages
                ) {

                    break;

                }

                page++;

            }

            satelliteSelect.replaceChildren(

                createOption(
                    "",
                    satellites.length

                        ? "위성을 선택하세요."

                        : "등록된 위성이 없습니다."
                )

            );

            for (const satellite of satellites.slice(0, 1000)) {

                satelliteSelect.appendChild(

                    createOption(

                        satellite.noradId,

                        `${satellite.name} (${satellite.noradId})`

                    )

                );

            }

            satelliteSelect.disabled =
                satellites.length === 0;

            if (satellites.length >= 1000) {

                showMessage(
                    "위성 선택 목록은 최대 1,000개까지 표시합니다."
                );

            }

        } catch (error) {

            satelliteSelect.replaceChildren(

                createOption("", "위성 조회 실패")

            );

            showMessage(formatError(error), true);

        }

    }


    // ========================================
    // Load Orbital Elements
    // ========================================

    async function loadOrbitalElements() {

        const sequence = ++requestSequence;

        const noradId = satelliteSelect.value;

        loading = true;

        orbitalElements = [];

        clearMessage();

        startInput.value = "";

        epochInformation.textContent =
            "궤도 데이터를 선택해 주세요.";

        elementSelect.replaceChildren(

            createOption(

                "",

                noradId

                    ? "궤도 데이터를 불러오는 중입니다."

                    : "위성을 먼저 선택하세요."

            )

        );

        updateControls();

        try {

            if (!noradId) {

                return;

            }

            const response =
                await orbitalElementApi.listBySatellite(

                    noradId,

                    {

                        page: 0,

                        size: 100

                    }

                );

            if (sequence !== requestSequence) {

                return;

            }

            if (!Array.isArray(response?.content)) {

                throw new Error(
                    "궤도 데이터 응답 형식이 올바르지 않습니다."
                );

            }

            orbitalElements = response.content;

            elementSelect.replaceChildren(

                createOption(

                    "",

                    orbitalElements.length

                        ? "궤도 데이터를 선택하세요."

                        : "등록된 궤도 데이터가 없습니다."

                )

            );

            for (const record of orbitalElements) {

                if (!Number.isSafeInteger(record.id)) {

                    continue;

                }

                elementSelect.appendChild(

                    createOption(

                        record.id,

                        `#${record.id} · ${record.orbitFormat} · ${record.epochUtc}`

                    )

                );

            }

            if (response.totalElements > 100) {

                showMessage(

                    "가장 최근의 궤도 데이터 100개를 표시합니다."

                );

            }

            if (elementSelect.options.length > 1) {

                elementSelect.selectedIndex = 1;

                updateSelectedElement();

            }

        } catch (error) {

            if (sequence === requestSequence) {

                elementSelect.replaceChildren(

                    createOption("", "궤도 데이터 조회 실패")

                );

                showMessage(
                    formatError(error),
                    true
                );

            }

        } finally {

            if (sequence === requestSequence) {

                loading = false;

                updateControls();

            }

        }

    }


    // ========================================
    // Orbital Epoch
    // ========================================

    function updateSelectedElement() {

        const record = selectedElement();

        if (!record) {

            startInput.value = "";

            epochInformation.textContent =
                "궤도 데이터를 선택해 주세요.";

        } else {

            epochInformation.textContent =

                `기준 시각: ${record.epochUtc}`;

            startInput.value =

                record.epochUtc.slice(0, 19) + "Z";

        }

        updateControls();

    }


    // ========================================
    // Read Request
    // ========================================

    function readRequest() {

        const record = selectedElement();

        if (!record) {

            throw new Error(
                "궤도 데이터를 선택해 주세요."
            );

        }

        const startUtc = startInput.value.trim();

        const startTime = Date.parse(startUtc);

        if (
            !/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$/.test(startUtc)

            || !Number.isFinite(startTime)

            || new Date(startTime).toISOString()
                !== startUtc.replace(/Z$/, ".000Z")
        ) {

            throw new Error(

                "시작 시각을 UTC 형식으로 입력해 주세요. "

                + "예: 2026-11-26T10:00:00Z"

            );

        }

        if (getSampleCount() > 10000) {

            throw new Error(

                "최대 샘플 수는 10,000개입니다. "

                + "시간을 줄이거나 샘플 간격을 늘려 주세요."

            );

        }

        return {

            orbitalElementId:
                record.id,

            startUtc,

            durationSeconds:
                Number(durationSelect.value),

            stepSeconds:
                Number(stepSelect.value)

        };

    }


    // ========================================
    // Generation State
    // ========================================

    function setGenerating(value) {

        generating = value;

        satelliteSelect.disabled = value;

        startInput.disabled = value;

        durationSelect.disabled = value;

        stepSelect.disabled = value;

        fileInput.disabled = value;

        generateButton.textContent = value

            ? "궤도 계산 중..."

            : "궤도 전파 실행";

        form.setAttribute(
            "aria-busy",
            String(value)
        );

        updateControls();

    }


    // ========================================
    // Execute Native Trajectory
    // ========================================

    async function generateTrajectory() {

        if (generating || loading) {

            return;

        }

        if (fileInput.disabled) {

            showMessage(
                "현재 궤적 파일을 처리하고 있습니다.",
                true
            );

            return;

        }

        clearMessage();

        let request;

        try {

            request = readRequest();

        } catch (error) {

            showMessage(formatError(error), true);

            return;

        }

        setGenerating(true);

        try {

            const trajectory =
                await trajectoryApi.generate(request);

            if (

                trajectory.orbitalElementId
                    !== request.orbitalElementId

                || !Array.isArray(trajectory.samples)

                || trajectory.samples.length
                    !== getSampleCount()

            ) {

                throw new Error(
                    "궤도 계산 결과가 요청과 일치하지 않습니다."
                );

            }

            applyTrajectory(trajectory);

            const time = Number.isFinite(
                trajectory.executionTimeMs
            )

                ? `${trajectory.executionTimeMs.toFixed(3)} ms`

                : "--";

            showMessage(

                "SGP4 궤도 전파가 완료되었습니다.\n"

                + `샘플 수: ${trajectory.samples.length}개\n`

                + `네이티브 프로세스 실행 시간: ${time}`

            );

            console.info(

                "[ORBIT-Lab] Native trajectory generated",

                {

                    noradId: trajectory.noradId,

                    samples: trajectory.samples.length

                }

            );

        } catch (error) {

            showMessage(formatError(error), true);

            console.error(

                "[ORBIT-Lab] 궤도 전파 실패",

                error

            );

        } finally {

            setGenerating(false);

        }

    }


    // ========================================
    // Event Binding
    // ========================================

    satelliteSelect.addEventListener(

        "change",

        loadOrbitalElements

    );

    elementSelect.addEventListener(

        "change",

        updateSelectedElement

    );

    durationSelect.addEventListener(

        "change",

        updateControls

    );

    stepSelect.addEventListener(

        "change",

        updateControls

    );

    form.addEventListener(

        "submit",

        event => {

            event.preventDefault();

            generateTrajectory();

        }

    );

    updateControls();

    await loadSatellites();

}