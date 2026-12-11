import {

    loadCatalog,

    loadFrame

} from "../models/largeScaleVisualizationModel.js";

import {

    LargeScaleVisualizationView

} from "../views/largeScaleVisualizationView.js";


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

    "ls-reset-camera"

];


let catalog;

let view;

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

        "프레임을 불러오지 못했습니다."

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

        "프레임을 불러오는 중입니다."

    );

    const start = performance.now();

    try {

        const values = await loadFrame(

            catalog,

            index,

            controller.signal

        );

        if (own !== generation) {

            return;

        }

        const loadMs =
            performance.now() - start;

        view.applyFrame(

            index,

            values,

            loadMs

        );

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

        pause();

        byId("ls-slider").value =
            String(current);

        showError(

            controller.signal.aborted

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

        catalog = await loadCatalog(

            AbortSignal.timeout(15000)

        );

        view = new LargeScaleVisualizationView(

            catalog,

            index => view.showSelection(index)

        );

        await showFrame(0);

        byId("ls-slider").max =
            String(catalog.frameCount - 1);


        // Enable controls.

        controls.forEach(id => {

            byId(id).disabled = false;

        });


        // Object type filters.

        document.querySelectorAll(

            "[data-type]"

        ).forEach(input => {

            input.disabled = false;

            input.addEventListener(

                "change",

                () => view.setFilter(

                    input.dataset.type,

                    input.checked

                )

            );

        });


        // Play button.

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


        // Pause button.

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


        // Restart button.

        byId("ls-first").addEventListener(

            "click",

            () => seek(0)

        );


        // Timeline slider.

        byId("ls-slider").addEventListener(

            "change",

            event => seek(

                Number(event.target.value)

            )

        );


        // Playback speed.

        byId("ls-speed").addEventListener(

            "change",

            schedule

        );


        // Reset camera.

        byId("ls-reset-camera").addEventListener(

            "click",

            () => view.resetCamera()

        );


        // Pause playback while page is hidden.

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


        // Cancel pending requests on page exit.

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