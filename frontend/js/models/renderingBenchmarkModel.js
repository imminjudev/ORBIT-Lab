import {
    loadCatalog,
    loadFrame
} from "./largeScaleVisualizationModel.js";

import {
    loadConjunctionTimeline,
    loadConjunctionFrame
} from "./conjunctionVisualizationModel.js";


export const SETTINGS = Object.freeze({

    sizes: [
        100,
        1000,
        5000,
        10000,
        20000,
        32652
    ],

    repetitions: 3,

    warmupMs: 2000,

    measurementMs: 5000,

    updateIntervalMs: 500,

    width: 960,

    height: 540,

    sourceFrames: 10,

    lineCount: 200

});


export function statistics(values) {

    if (!values.length) {
        throw new Error("측정 데이터가 없습니다.");
    }

    if (values.some(
        value => !Number.isFinite(value) || value < 0
    )) {
        throw new Error("유효하지 않은 측정값입니다.");
    }

    const sorted = [...values].sort((a, b) => a - b);

    function percentile(p) {

        const index = (sorted.length - 1) * p;

        const lower = Math.floor(index);
        const upper = Math.ceil(index);

        return sorted[lower]
            + (sorted[upper] - sorted[lower])
            * (index - lower);

    }

    return {

        samples: sorted.length,

        mean: sorted.reduce(
            (sum, value) => sum + value,
            0
        ) / sorted.length,

        p50: percentile(0.50),

        p95: percentile(0.95),

        p99: percentile(0.99),

        max: sorted[sorted.length - 1]

    };

}


export function createCases() {

    const cases = [];

    for (const count of SETTINGS.sizes) {

        cases.push({
            method: "Entity",
            count,
            lines: false
        });

        cases.push({
            method: "PointPrimitive",
            count,
            lines: false
        });

    }

    cases.push({

        method: "PointPrimitive",

        count: SETTINGS.sizes.at(-1),

        lines: true

    });

    return cases;

}


async function timed(operation) {

    const start = performance.now();

    const value = await operation();

    return {

        value,

        milliseconds: performance.now() - start

    };

}


export async function prepareDataset(signal, onProgress) {

    const C = window.Cesium;

    if (!C) {
        throw new Error("CesiumJS 로딩 실패");
    }

    const catalog = await loadCatalog(signal);

    const timeline = await loadConjunctionTimeline(
        catalog,
        signal
    );

    if (
        catalog.objectCount !== SETTINGS.sizes.at(-1)
        || timeline.totalOccurrences !== 7928854
    ) {
        throw new Error("연구 데이터 규모가 일치하지 않습니다.");
    }

    const idToIndex = new Map(
        catalog.objects.map(
            (object, index) => [object.id, index]
        )
    );

    const frames = [];

    const positionApiMs = [];
    const pairApiMs = [];

    const rotation = new C.Matrix3();

    const scratch = new C.Cartesian3();
    const fixed = new C.Cartesian3();

    for (
        let index = 0;
        index < SETTINGS.sourceFrames;
        index++
    ) {

        signal.throwIfAborted();

        // API requests measured separately.

        const positionResult = await timed(
            () => loadFrame(catalog, index, signal)
        );

        const pairResult = await timed(
            () => loadConjunctionFrame(
                timeline,
                index,
                signal
            )
        );

        positionApiMs.push(
            positionResult.milliseconds
        );

        pairApiMs.push(
            pairResult.milliseconds
        );

        const utc = new Date(
            Date.parse(catalog.startUtc)
            + index * catalog.stepSeconds * 1000
        );

        const date = C.JulianDate.fromDate(utc);

        C.Transforms.computeTemeToPseudoFixedMatrix(
            date,
            rotation
        );

        const source = positionResult.value;

        const coordinates = new Float64Array(
            source.length
        );

        const valid = new Uint8Array(
            catalog.objectCount
        );

        for (
            let i = 0;
            i < catalog.objectCount;
            i++
        ) {

            const offset = i * 3;

            const x = source[offset];
            const y = source[offset + 1];
            const z = source[offset + 2];

            if (
                !Number.isFinite(x)
                || !Number.isFinite(y)
                || !Number.isFinite(z)
            ) {

                coordinates[offset] = NaN;
                coordinates[offset + 1] = NaN;
                coordinates[offset + 2] = NaN;

                continue;

            }

            valid[i] = 1;

            C.Cartesian3.fromElements(
                x * 1000,
                y * 1000,
                z * 1000,
                scratch
            );

            C.Matrix3.multiplyByVector(
                rotation,
                scratch,
                fixed
            );

            coordinates[offset] = fixed.x;
            coordinates[offset + 1] = fixed.y;
            coordinates[offset + 2] = fixed.z;

        }

        const lines = pairResult.value
            .slice(0, SETTINGS.lineCount)
            .map(pair => {

                const a = idToIndex.get(pair.a);
                const b = idToIndex.get(pair.b);

                if (
                    a === undefined
                    || b === undefined
                    || !valid[a]
                    || !valid[b]
                ) {
                    throw new Error(
                        "연결선의 물체 좌표가 올바르지 않습니다."
                    );
                }

                return { a, b };

            });

        if (lines.length !== SETTINGS.lineCount) {
            throw new Error("연결선 실험 데이터 부족");
        }

        frames.push({

            index,
            date,
            coordinates,
            valid,
            lines

        });

        onProgress(index + 1, SETTINGS.sourceFrames);

    }

    return {

        catalog,

        frames,

        totalOccurrences: timeline.totalOccurrences,

        api: {

            positionSamplesMs: positionApiMs,

            conjunctionSamplesMs: pairApiMs,

            position: statistics(positionApiMs),

            conjunction: statistics(pairApiMs),

            positionFrameBytes: catalog.frameBytes

        }

    };

}