import {

    SETTINGS,

    statistics,

    createCases,

    prepareDataset

} from "../models/renderingBenchmarkModel.js";

import {

    RenderingBenchmarkView

} from "../views/renderingBenchmarkView.js";


const byId = id =>
    document.getElementById(id);

const format = n =>
    n.toLocaleString("ko-KR");

const text = (id, value) => {

    byId(id).textContent = value;

};


let activeController = null;

let view = null;

let report = null;


// ============================================
// 1. Experiment table
// ============================================

function appendRow(bodyId, values) {

    const row = document.createElement("tr");

    for (const value of values) {

        const cell = document.createElement("td");

        cell.textContent = value;

        row.append(cell);

    }

    byId(bodyId).append(row);

}


function appendResult(result) {

    appendRow("rb-results", [

        result.method,

        format(result.count),

        result.lines ? "200개" : "없음",

        result.repetition,

        result.fps.toFixed(2),

        result.frameTime.p95.toFixed(3),

        result.frameTime.p99.toFixed(3),

        result.cpuSubmission.mean.toFixed(3)

    ]);

    text(
        "rb-fps",
        result.fps.toFixed(2)
    );

}


// ============================================
// 2. Summarize repeated measurements
// ============================================

function summarize(runs, cases) {

    return cases.map(test => {

        const group = runs.filter(run =>

            run.method === test.method

            && run.count === test.count

            && run.lines === test.lines

        );

        if (group.length !== SETTINGS.repetitions) {

            throw new Error(
                "반복 실험 횟수 불일치"
            );

        }

        const median = values =>
            statistics(values).p50;

        return {

            ...test,

            repetitions: group.length,

            medianFps: median(
                group.map(run => run.fps)
            ),

            medianP50FrameMs: median(
                group.map(run => run.frameTime.p50)
            ),

            medianP95FrameMs: median(
                group.map(run => run.frameTime.p95)
            ),

            medianP99FrameMs: median(
                group.map(run => run.frameTime.p99)
            ),

            medianCpuSubmissionMs: median(
                group.map(run => run.cpuSubmission.mean)
            ),

            medianUpdateMs: median(
                group.map(run => run.updateTime.mean)
            ),

            medianCreationMs: median(
                group.map(run => run.creationMs)
            ),

            maximumMissedUpdates: Math.max(
                ...group.map(run => run.missedUpdates)
            ),

            maximumObservedJsHeapMiB: group.every(
                run =>
                    run.heapBeforeBytes !== null
                    && run.heapAfterBytes !== null
            )
                ? Math.max(
                    ...group.flatMap(run => [
                        run.heapBeforeBytes,
                        run.heapAfterBytes
                    ])
                ) / 1048576
                : null

        };

    });

}


function renderComparison(scaling, api) {

    const comparison = [];

    for (const count of SETTINGS.sizes) {

        const entity = scaling.find(row =>

            row.method === "Entity"

            && row.count === count

            && !row.lines

        );

        const primitive = scaling.find(row =>

            row.method === "PointPrimitive"

            && row.count === count

            && !row.lines

        );

        const ratio =
            primitive.medianFps / entity.medianFps;

        comparison.push({

            objects: count,

            entityFps: entity.medianFps,

            primitiveFps: primitive.medianFps,

            fpsRatio: ratio,

            cpuTimeRatio:

                primitive.medianCpuSubmissionMs > 0

                    ? entity.medianCpuSubmissionMs
                      / primitive.medianCpuSubmissionMs

                    : null

        });

        appendRow("rb-comparison", [

            format(count),

            entity.medianFps.toFixed(2),

            primitive.medianFps.toFixed(2),

            `${ratio.toFixed(3)}배`

        ]);

    }

    const withoutLines = scaling.find(row =>

        row.method === "PointPrimitive"

        && row.count === SETTINGS.sizes.at(-1)

        && !row.lines

    );

    const withLines = scaling.find(row => row.lines);

    const lineComparison = {

        withoutLinesFps:
            withoutLines.medianFps,

        withLinesFps:
            withLines.medianFps,

        fpsReductionPercent:

            100 * (

                1 - withLines.medianFps
                    / withoutLines.medianFps

            )

    };

    text(

        "rb-api-result",

        `좌표 API 수신·디코딩 P50: `

        + `${api.position.p50.toFixed(3)}ms · `

        + `근접 접근 API 수신·디코딩 P50: `

        + `${api.conjunction.p50.toFixed(3)}ms`

    );

    text(

        "rb-line-result",

        `전체 물체 연결선 OFF: `

        + `${withoutLines.medianFps.toFixed(2)} FPS · `

        + `ON: ${withLines.medianFps.toFixed(2)} FPS · `

        + `FPS 감소율: `

        + `${lineComparison.fpsReductionPercent.toFixed(2)}%`

    );

    return {

        comparison,

        lineComparison

    };

}


// ============================================
// 3. Execute full benchmark
// ============================================

async function start() {

    if (activeController) {

        return;

    }

    const controller = new AbortController();

    activeController = controller;

    report = null;

    const signal = controller.signal;

    const runs = [];

    const cases = createCases();

    const total = cases.length * SETTINGS.repetitions;

    byId("rb-start").disabled = true;

    byId("rb-stop").disabled = false;

    byId("rb-download").disabled = true;

    byId("rb-error").hidden = true;

    byId("rb-results").replaceChildren();

    byId("rb-comparison").replaceChildren();

    byId("rb-progress-bar").max = total;

    byId("rb-progress-bar").value = 0;

    text("rb-progress", `0 / ${total}`);

    text("rb-fps", "--");

    text("rb-api-result", "--");

    text("rb-line-result", "--");

    let timeout = null;

    try {

        if (document.hidden) {

            throw new Error(
                "활성 브라우저 탭에서 실행해 주세요."
            );

        }

        // Prepare actual datasets before rendering tests.

        timeout = setTimeout(() => {

            controller.abort(
                new Error("연구 데이터 로딩 시간 초과")
            );

        }, 120000);

        const dataset = await prepareDataset(

            signal,

            (current, count) => text(

                "rb-status",

                `연구 데이터 로딩 ${current} / ${count}`

            )

        );

        clearTimeout(timeout);

        timeout = null;

        signal.throwIfAborted();

        view = new RenderingBenchmarkView(dataset);

        const environment = view.environment();

        const startedAtUtc = new Date().toISOString();

        // Reverse the case order on even repetitions.

        for (

            let repetition = 1;

            repetition <= SETTINGS.repetitions;

            repetition++

        ) {

            const order = repetition % 2 === 1

                ? cases

                : [...cases].reverse();

            for (const test of order) {

                signal.throwIfAborted();

                text(
                    "rb-method",
                    test.method
                );

                text(
                    "rb-count",
                    format(test.count)
                );

                const result = await view.run(

                    test,

                    repetition,

                    signal,

                    phase => text(

                        "rb-status",

                        `${test.method} · `

                        + `${format(test.count)}개 · `

                        + `${repetition}회차 · ${phase}`

                    )

                );

                runs.push(result);

                appendResult(result);

                byId("rb-progress-bar").value =
                    runs.length;

                text(

                    "rb-progress",

                    `${runs.length} / ${total}`

                );

                // Clean resources between conditions.

                view.clear();

                view.viewer.render();

            }

        }

        const scaling = summarize(runs, cases);

        const summary = renderComparison(

            scaling,

            dataset.api

        );

        report = {

            project: "ORBIT-Lab",

            step: 76,

            schemaVersion: "1.0.0",

            startedAtUtc,

            completedAtUtc: new Date().toISOString(),

            datasetSha256:
                dataset.catalog.datasetSha256,

            startUtc:
                dataset.catalog.startUtc,

            sourceObjectCount:
                dataset.catalog.objectCount,

            sourceFrameIndices:
                dataset.frames.map(frame => frame.index),

            sourcePairOccurrences:
                dataset.totalOccurrences,

            settings: SETTINGS,

            environment,

            experimentCount: runs.length,

            referenceFrame: "Pseudo-fixed",

            method:

                "Controlled Cesium browser rendering benchmark",

            api: dataset.api,

            scaling,

            comparison: summary.comparison,

            lineComparison: summary.lineComparison,

            runs,

            completed: runs.length === total,

            gpuExecutionTimeMeasured: false,

            fullApplicationPerformanceMeasured: false

        };

        byId("rb-download").disabled = false;

        text(

            "rb-status",

            `전체 ${runs.length}개 실험 완료. `

            + "연구 보고서를 저장해 주세요."

        );

    } catch (error) {

        report = null;

        byId("rb-error").hidden = false;

        text(

            "rb-error",

            error?.message

                ?? String(error)

        );

        text(

            "rb-status",

            "실험이 중단되었습니다. 다시 시작할 수 있습니다."

        );

    } finally {

        clearTimeout(timeout);

        view?.destroy();

        view = null;

        activeController = null;

        byId("rb-start").disabled = false;

        byId("rb-stop").disabled = true;

    }

}


// ============================================
// 4. Export actual measurements
// ============================================

function download() {

    if (!report?.completed) {

        return;

    }

    const content =
        JSON.stringify(report, null, 2);

    const blob = new Blob(

        [content],

        { type: "application/json" }

    );

    const url = URL.createObjectURL(blob);

    const link = document.createElement("a");

    link.href = url;

    link.download =
        "orbitlab-step76-browser.json";

    document.body.append(link);

    link.click();

    link.remove();

    setTimeout(() => {

        URL.revokeObjectURL(url);

    }, 1000);

}


// ============================================
// 5. User controls and experiment protection
// ============================================

byId("rb-start").addEventListener(

    "click",

    start

);

byId("rb-stop").addEventListener(

    "click",

    () => activeController?.abort(

        new Error("사용자가 실험을 중단했습니다.")

    )

);

byId("rb-download").addEventListener(

    "click",

    download

);

document.addEventListener(

    "visibilitychange",

    () => {

        if (document.hidden) {

            activeController?.abort(

                new Error("탭 전환으로 실험이 중단되었습니다.")

            );

        }

    }

);

window.addEventListener(

    "resize",

    () => activeController?.abort(

        new Error("창 크기 변경으로 실험이 중단되었습니다.")

    )

);

window.addEventListener(

    "pagehide",

    () => activeController?.abort(

        new Error("페이지가 종료되었습니다.")

    )

);