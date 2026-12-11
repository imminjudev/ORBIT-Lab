import {

    loadCatalog,

    loadFrame

} from "../models/largeScaleVisualizationModel.js";

import {

    loadConjunctionTimeline,

    loadConjunctionFrame

} from "../models/conjunctionVisualizationModel.js";

import {

    LargeScaleVisualizationView

} from "../views/largeScaleVisualizationView.js";

import {

    ConjunctionVisualizationView

} from "../views/conjunctionVisualizationView.js";


const byId = id =>
    document.getElementById(id);

const text = (id, value) => {

    byId(id).textContent = value;

};


const controls = [

    "ls-play",

    "ls-pause",

    "ls-first",

    "ls-speed",

    "ls-slider",

    "ls-reset-camera",

    "cj-show-lines",

    "cj-threshold"

];


let catalog;
let timeline;

let view;
let conjunctionView;

let current = 0;

let playing = false;
let busy = false;

let timer = null;
let request = null;

let generation = 0;


// ============================================
// Playback State
// ============================================

function pause() {

    playing = false;

    clearTimeout(timer);

    timer = null;

}


function showError(error) {

    byId("ls-error").hidden = false;

    text(

        "ls-error",

        error.message || "시각화 오류"

    );

    text(

        "ls-status",

        "시각화 데이터를 불러오지 못했습니다."

    );

}


// ============================================
// Playback Scheduler
// ============================================

function schedule() {

    clearTimeout(timer);

    if (!playing || busy) {

        return;

    }

    if (current >= catalog.frameCount - 1) {

        pause();

        text(

            "ls-status",

            "재생 완료"

        );

        return;

    }

    const delay =

        1000

        * catalog.stepSeconds

        / Number(byId("ls-speed").value);

    timer = setTimeout(

        () => showFrame(current + 1)
            .catch(() => {}),

        delay

    );

}


// ============================================
// Frame Loading
// ============================================

async function showFrame(index) {

    const own = ++generation;

    request?.abort();

    request = new AbortController();

    const controller = request;

    busy = true;

    clearTimeout(timer);

    const timeout = setTimeout(

        () => controller.abort("timeout"),

        15000

    );

    text(

        "ls-status",

        "좌표 및 근접 접근 데이터를 불러오는 중입니다."

    );

    const start = performance.now();

    try {

        // Load synchronized position and proximity data.

        const [positions, pairs] = await Promise.all([

            loadFrame(

                catalog,

                index,

                controller.signal

            ),

            loadConjunctionFrame(

                timeline,

                index,

                controller.signal

            )

        ]);

        if (own !== generation) {

            return;

        }

        const loadMs =
            performance.now() - start;

        // Verify pair references before changing the view.

        for (const pair of pairs) {

            const a =
                conjunctionView.idToIndex.get(pair.a);

            const b =
                conjunctionView.idToIndex.get(pair.b);

            if (a === undefined || b === undefined) {

                throw new Error(
                    "근접 접근 물체의 식별 번호가 일치하지 않습니다."
                );

            }

            for (const objectIndex of [a, b]) {

                const offset = objectIndex * 3;

                if (

                    !Number.isFinite(positions[offset])

                    || !Number.isFinite(positions[offset + 1])

                    || !Number.isFinite(positions[offset + 2])

                ) {

                    throw new Error(
                        "근접 접근 물체의 좌표가 유효하지 않습니다."
                    );

                }

            }

        }

        // 1. Update satellite positions.

        view.applyFrame(

            index,

            positions,

            loadMs

        );

        // 2. Update proximity lines and research metrics.

        conjunctionView.applyFrame(

            index,

            pairs,

            positions

        );

        // 3. Synchronize playback controls.

        current = index;

        byId("ls-slider").value =
            String(index);

        byId("ls-error").hidden = true;

        text(

            "ls-status",

            playing ? "재생 중" : "일시정지"

        );

    } catch (error) {

        if (own !== generation) {

            return;

        }

        const timedOut =
            controller.signal.aborted;

        controller.abort();

        pause();

        byId("ls-slider").value =
            String(current);

        showError(

            timedOut

                ? new Error("프레임 요청 시간 초과")

                : error

        );

        throw error;

    } finally {

        clearTimeout(timeout);

        if (own === generation) {

            busy = false;

            schedule();

        }

    }

}


// ============================================
// Timeline Seeking
// ============================================

function seek(index) {

    pause();

    showFrame(index).catch(() => {});

}


// ============================================
// Initialization
// ============================================

async function initialize() {

    try {

        // 1. Load satellite metadata.

        catalog = await loadCatalog(

            AbortSignal.timeout(15000)

        );

        // 2. Load conjunction timeline.

        timeline = await loadConjunctionTimeline(

            catalog,

            AbortSignal.timeout(15000)

        );

        // 3. Initialize Cesium and analysis views.

        view = new LargeScaleVisualizationView(

            catalog,

            index => view.showSelection(index)

        );

        conjunctionView = new ConjunctionVisualizationView(

            view,

            timeline,

            index => seek(index)

        );

        await showFrame(0);

        byId("ls-slider").max =
            String(catalog.frameCount - 1);

        controls.forEach(id => {

            byId(id).disabled = false;

        });


        // 4. Object type filters.

        document.querySelectorAll(

            "[data-type]"

        ).forEach(input => {

            input.disabled = false;

            input.addEventListener(

                "change",

                () => {

                    view.setFilter(

                        input.dataset.type,

                        input.checked

                    );

                    conjunctionView.refreshPairs();

                }

            );

        });


        // 5. Conjunction filters.

        byId("cj-threshold").addEventListener(

            "change",

            () => conjunctionView.refreshPairs()

        );

        byId("cj-show-lines").addEventListener(

            "change",

            () => conjunctionView.refreshPairs()

        );


        // 6. Play.

        byId("ls-play").addEventListener(

            "click",

            () => {

                if (playing) {

                    return;

                }

                playing = true;

                text(
                    "ls-status",
                    "재생 중"
                );

                if (

                    current === catalog.frameCount - 1

                ) {

                    showFrame(0).catch(() => {});

                } else {

                    schedule();

                }

            }

        );


        // 7. Pause.

        byId("ls-pause").addEventListener(

            "click",

            () => {

                pause();

                text(
                    "ls-status",
                    "일시정지"
                );

            }

        );


        // 8. Restart and timeline navigation.

        byId("ls-first").addEventListener(

            "click",

            () => seek(0)

        );

        byId("ls-slider").addEventListener(

            "change",

            event => seek(

                Number(event.target.value)

            )

        );

        byId("ls-speed").addEventListener(

            "change",

            schedule

        );


        // 9. Camera control.

        byId("ls-reset-camera").addEventListener(

            "click",

            () => view.resetCamera()

        );


        // Pause before focusing a proximity pair.

        byId("cj-pairs-body").addEventListener(

            "click",

            event => {

                if (event.target.closest(".cj-focus")) {

                    pause();

                    text(
                        "ls-status",
                        "일시정지"
                    );

                }

            },

            true

        );


        // 10. Page lifecycle.

        document.addEventListener(

            "visibilitychange",

            () => {

                if (document.hidden) {

                    pause();

                    text(
                        "ls-status",
                        "일시정지"
                    );

                }

            }

        );

        window.addEventListener(

            "pagehide",

            () => {

                pause();

                generation++;

                request?.abort();

            }

        );

    } catch (error) {

        pause();

        showError(error);

    }

}


initialize();