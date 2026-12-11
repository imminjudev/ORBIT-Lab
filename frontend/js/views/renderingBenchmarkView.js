import {

    SETTINGS,

    statistics

} from "../models/renderingBenchmarkModel.js";


function nextFrame(signal) {

    return new Promise((resolve, reject) => {

        if (signal.aborted) {

            reject(signal.reason);

            return;

        }

        const id = requestAnimationFrame(() => {

            signal.removeEventListener(
                "abort",
                abort
            );

            resolve();

        });

        function abort() {

            cancelAnimationFrame(id);

            reject(signal.reason);

        }

        signal.addEventListener(
            "abort",
            abort,
            { once: true }
        );

    });

}


function heapBytes() {

    const value =
        performance.memory?.usedJSHeapSize;

    return Number.isFinite(value)
        ? value
        : null;

}


export class RenderingBenchmarkView {

    constructor(dataset) {

        this.C = window.Cesium;

        this.dataset = dataset;

        const C = this.C;

        // 1. Fixed rendering environment.

        this.viewer = new C.Viewer(

            "rb-cesium",

            {

                baseLayer: false,

                baseLayerPicker: false,

                geocoder: false,

                homeButton: false,

                sceneModePicker: false,

                navigationHelpButton: false,

                animation: false,

                timeline: false,

                fullscreenButton: false,

                infoBox: false,

                selectionIndicator: false,

                skyBox: false,

                skyAtmosphere: false,

                scene3DOnly: true,

                shouldAnimate: false,

                requestRenderMode: false,

                useDefaultRenderLoop: false,

                useBrowserRecommendedResolution: true,

                terrainProvider:
                    new C.EllipsoidTerrainProvider()

            }

        );

        this.viewer.resolutionScale = 1;

        const scene = this.viewer.scene;

        scene.backgroundColor =
            C.Color.fromCssColorString("#f1f5f9");

        scene.globe.baseColor =
            C.Color.fromCssColorString("#cbd5e1");

        scene.globe.enableLighting = false;

        scene.globe.showGroundAtmosphere = false;

        scene.screenSpaceCameraController.enableInputs =
            false;

        scene.rethrowRenderErrors = true;

        if (scene.sun) {

            scene.sun.show = false;

        }

        if (scene.moon) {

            scene.moon.show = false;

        }

        this.viewer.camera.setView({

            destination: C.Cartesian3.fromDegrees(

                127,

                25,

                29000000

            ),

            orientation: {

                heading: 0,

                pitch: -Math.PI / 2,

                roll: 0

            }

        });

        this.viewer.resize();

        this.collection = null;

        this.lineCollection = null;

        this.objects = [];

        this.lines = [];

        this.position = new C.Cartesian3();

        this.renderedFrames = 0;

        this.removeRenderListener =
            scene.postRender.addEventListener(() => {

                this.renderedFrames++;

            });

        this.viewer.render();

        this.assertResolution();

    }


    // ============================================
    // 2. Environment validation
    // ============================================

    assertResolution() {

        const canvas = this.viewer.scene.canvas;

        if (

            canvas.width !== SETTINGS.width

            || canvas.height !== SETTINGS.height

        ) {

            throw new Error(

                `렌더링 해상도 불일치: `

                + `${canvas.width} × ${canvas.height}`

            );

        }

    }


    environment() {

        const canvas = this.viewer.scene.canvas;

        let renderer = null;

        let vendor = null;

        try {

            const gl = canvas.getContext("webgl2")
                || canvas.getContext("webgl");

            const extension = gl?.getExtension(
                "WEBGL_debug_renderer_info"
            );

            if (gl && extension) {

                renderer = gl.getParameter(
                    extension.UNMASKED_RENDERER_WEBGL
                );

                vendor = gl.getParameter(
                    extension.UNMASKED_VENDOR_WEBGL
                );

            }

        } catch {

            // GPU information is optional.

        }

        return {

            cesiumVersion: this.C.VERSION,

            userAgent: navigator.userAgent,

            logicalProcessors:
                navigator.hardwareConcurrency ?? null,

            deviceMemoryGiB:
                navigator.deviceMemory ?? null,

            devicePixelRatio:
                window.devicePixelRatio,

            screenWidth:
                window.screen.width,

            screenHeight:
                window.screen.height,

            canvasWidth: canvas.width,

            canvasHeight: canvas.height,

            gpuRenderer: renderer,

            gpuVendor: vendor,

            jsHeapAvailable:
                heapBytes() !== null

        };

    }


    // ============================================
    // 3. Create rendering objects
    // ============================================

    configure(test) {

        this.clear();

        this.test = test;

        const C = this.C;

        const start = performance.now();

        const color =
            C.Color.fromCssColorString("#2563eb");

        if (test.method === "Entity") {

            this.viewer.entities.suspendEvents();

            try {

                for (let i = 0; i < test.count; i++) {

                    const object =
                        this.viewer.entities.add({

                            id: `benchmark-${i}`,

                            show: false,

                            position:
                                new C.ConstantPositionProperty(
                                    new C.Cartesian3()
                                ),

                            point: {

                                pixelSize: 3,

                                color,

                                outlineWidth: 0

                            }

                        });

                    this.objects.push(object);

                }

            } finally {

                this.viewer.entities.resumeEvents();

            }

        } else {

            this.collection =
                this.viewer.scene.primitives.add(

                    new C.PointPrimitiveCollection()

                );

            for (let i = 0; i < test.count; i++) {

                this.objects.push(

                    this.collection.add({

                        show: false,

                        position: new C.Cartesian3(),

                        pixelSize: 3,

                        color,

                        outlineWidth: 0

                    })

                );

            }

        }

        if (test.lines) {

            this.lineCollection =
                this.viewer.scene.primitives.add(

                    new C.PolylineCollection()

                );

            for (
                let i = 0;
                i < SETTINGS.lineCount;
                i++
            ) {

                this.lines.push(

                    this.lineCollection.add({

                        show: false,

                        width: 2,

                        positions: [

                            new C.Cartesian3(),

                            new C.Cartesian3(1, 0, 0)

                        ],

                        material: C.Material.fromType(

                            "Color",

                            {
                                color: C.Color
                                    .fromCssColorString(
                                        "#2563eb"
                                    )
                            }

                        )

                    })

                );

            }

        }

        return performance.now() - start;

    }


    // ============================================
    // 4. Update actual orbital coordinates
    // ============================================

    applyFrame(index) {

        const C = this.C;

        const frame = this.dataset.frames[index];

        const coordinates = frame.coordinates;

        const valid = frame.valid;

        let visibleObjects = 0;

        this.viewer.clock.currentTime =
            C.JulianDate.clone(frame.date);

        for (let i = 0; i < this.objects.length; i++) {

            const object = this.objects[i];

            object.show = Boolean(valid[i]);

            if (!valid[i]) {

                continue;

            }

            visibleObjects++;

            const offset = i * 3;

            C.Cartesian3.fromElements(

                coordinates[offset],

                coordinates[offset + 1],

                coordinates[offset + 2],

                this.position

            );

            if (this.test.method === "Entity") {

                object.position.setValue(
                    this.position
                );

            } else {

                object.position = this.position;

            }

        }

        for (let i = 0; i < this.lines.length; i++) {

            const pair = frame.lines[i];

            const a = pair.a * 3;

            const b = pair.b * 3;

            const line = this.lines[i];

            line.positions = [

                new C.Cartesian3(

                    coordinates[a],

                    coordinates[a + 1],

                    coordinates[a + 2]

                ),

                new C.Cartesian3(

                    coordinates[b],

                    coordinates[b + 1],

                    coordinates[b + 2]

                )

            ];

            line.show = true;

        }

        return visibleObjects;

    }


    // ============================================
    // 5. Controlled rendering phase
    // ============================================

    async runPhase(durationMs, signal) {

        const frameIntervalsMs = [];

        const cpuSubmissionMs = [];

        const updateSamplesMs = [];

        const appliedSlots = [];

        const visibleCounts = [];

        let currentSlot = -1;

        await nextFrame(signal);

        const started = performance.now();

        let previous = started;

        let elapsed = 0;

        do {

            await nextFrame(signal);

            signal.throwIfAborted();

            if (document.hidden) {

                throw new Error(
                    "브라우저 탭이 비활성화되었습니다."
                );

            }

            this.assertResolution();

            const cpuStart = performance.now();

            const slot = Math.min(

                this.dataset.frames.length - 1,

                Math.floor(

                    (cpuStart - started)

                    / SETTINGS.updateIntervalMs

                )

            );

            // Target update frequency: 2 Hz.

            if (slot !== currentSlot) {

                const updateStart = performance.now();

                const visible = this.applyFrame(slot);

                updateSamplesMs.push(

                    performance.now() - updateStart

                );

                appliedSlots.push(slot);

                visibleCounts.push(visible);

                currentSlot = slot;

            }

            const before = this.renderedFrames;

            this.viewer.render();

            if (this.renderedFrames !== before + 1) {

                throw new Error(
                    "Cesium 렌더링 완료 이벤트 불일치"
                );

            }

            const finished = performance.now();

            cpuSubmissionMs.push(
                finished - cpuStart
            );

            frameIntervalsMs.push(
                finished - previous
            );

            previous = finished;

            elapsed = finished - started;

        } while (elapsed < durationMs);

        return {

            elapsedMs: elapsed,

            renderedFrames: frameIntervalsMs.length,

            fps:
                frameIntervalsMs.length * 1000 / elapsed,

            frameIntervalsMs,

            cpuSubmissionMs,

            updateSamplesMs,

            appliedSlots,

            minimumVisibleObjects:
                Math.min(...visibleCounts),

            maximumVisibleObjects:
                Math.max(...visibleCounts)

        };

    }


    // ============================================
    // 6. Execute one experimental condition
    // ============================================

    async run(test, repetition, signal, onPhase) {

        signal.throwIfAborted();

        const creationMs = this.configure(test);

        onPhase("워밍업");

        await this.runPhase(

            SETTINGS.warmupMs,

            signal

        );

        onPhase("성능 측정");

        const heapBefore = heapBytes();

        const measurement = await this.runPhase(

            SETTINGS.measurementMs,

            signal

        );

        const heapAfter = heapBytes();

        const expectedSlots = Math.min(

            SETTINGS.sourceFrames,

            Math.ceil(

                SETTINGS.measurementMs

                / SETTINGS.updateIntervalMs

            )

        );

        return {

            ...test,

            repetition,

            creationMs,

            elapsedMs: measurement.elapsedMs,

            renderedFrames: measurement.renderedFrames,

            fps: measurement.fps,

            minimumVisibleObjects:
                measurement.minimumVisibleObjects,

            maximumVisibleObjects:
                measurement.maximumVisibleObjects,

            appliedUpdates:
                measurement.appliedSlots.length,

            expectedUpdates: expectedSlots,

            missedUpdates: Math.max(

                0,

                expectedSlots
                - measurement.appliedSlots.length

            ),

            frameTime: statistics(
                measurement.frameIntervalsMs
            ),

            cpuSubmission: statistics(
                measurement.cpuSubmissionMs
            ),

            updateTime: statistics(
                measurement.updateSamplesMs
            ),

            heapBeforeBytes: heapBefore,

            heapAfterBytes: heapAfter,

            raw: {

                frameIntervalsMs:
                    measurement.frameIntervalsMs,

                cpuSubmissionMs:
                    measurement.cpuSubmissionMs,

                updateSamplesMs:
                    measurement.updateSamplesMs,

                appliedSlots:
                    measurement.appliedSlots

            }

        };

    }


    // ============================================
    // 7. Release experiment resources
    // ============================================

    clear() {

        this.viewer.entities.removeAll();

        if (this.collection) {

            this.viewer.scene.primitives.remove(
                this.collection
            );

            this.collection = null;

        }

        if (this.lineCollection) {

            this.viewer.scene.primitives.remove(
                this.lineCollection
            );

            this.lineCollection = null;

        }

        this.objects = [];

        this.lines = [];

    }


    destroy() {

        this.clear();

        this.removeRenderListener();

        if (!this.viewer.isDestroyed()) {

            this.viewer.destroy();

        }

    }

}