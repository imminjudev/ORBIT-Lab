const TYPES = [

    "PAYLOAD",
    "DEBRIS",
    "ROCKET BODY",
    "UNKNOWN"

];

const COLORS = [

    "#2563eb",
    "#64748b",
    "#1f2937",
    "#94a3b8"

];

const LABELS = [

    "위성",
    "우주 파편",
    "로켓 잔해",
    "기타"

];


const byId = id =>
    document.getElementById(id);

const number = n =>
    n.toLocaleString("ko-KR");

const text = (id, value) => {

    byId(id).textContent = value ?? "--";

};


export class LargeScaleVisualizationView {

    constructor(catalog, onPick) {

        this.catalog = catalog;

        this.C = window.Cesium;

        if (!this.C) {

            throw new Error(
                "CesiumJS를 불러오지 못했습니다."
            );

        }

        const C = this.C;


        // 1. Initialize Cesium Viewer.

        this.viewer = new C.Viewer(

            "ls-cesium",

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

                terrainProvider:
                    new C.EllipsoidTerrainProvider(),

                scene3DOnly: true,

                shouldAnimate: false,

                requestRenderMode: false

            }

        );

        const scene = this.viewer.scene;

        scene.backgroundColor =
            C.Color.fromCssColorString("#f1f5f9");

        scene.globe.baseColor =
            C.Color.fromCssColorString("#cbd5e1");

        scene.globe.showGroundAtmosphere = false;

        scene.globe.enableLighting = false;

        if (scene.sun) {

            scene.sun.show = false;

        }

        if (scene.moon) {

            scene.moon.show = false;

        }


        // 2. Load Earth imagery.
        // No Cesium ion token required.

        C.TileMapServiceImageryProvider.fromUrl(

            C.buildModuleUrl(
                "Assets/Textures/NaturalEarthII"
            )

        ).then(provider => {

            if (!this.viewer.isDestroyed()) {

                this.viewer.imageryLayers
                    .addImageryProvider(provider);

            }

        }).catch(error => {

            console.warn(
                "지구 이미지 로딩 실패: 기본 구체 사용",
                error
            );

        });


        // 3. Create a shared point collection.

        this.collection = scene.primitives.add(

            new C.PointPrimitiveCollection()

        );

        this.enabled = new Set(TYPES);

        this.valid = new Uint8Array(
            catalog.objectCount
        );

        this.points = catalog.objects.map(

            (object, index) => {

                const typeIndex = TYPES.indexOf(
                    object.type
                );

                return this.collection.add({

                    id: index,

                    position: new C.Cartesian3(),

                    show: false,

                    pixelSize:
                        typeIndex === 0 ? 4 : 3,

                    color: C.Color.fromCssColorString(
                        COLORS[typeIndex]
                    ),

                    outlineWidth: 0

                });

            }

        );


        // 4. Reusable coordinate objects.

        this.selected = null;

        this.position = new C.Cartesian3();

        this.fixed = new C.Cartesian3();

        this.rotation = new C.Matrix3();

        this.transform = new C.Matrix4();

        this.currentTime = null;


        // 5. Object picking.

        this.handler =
            new C.ScreenSpaceEventHandler(
                scene.canvas
            );

        this.handler.setInputAction(

            event => {

                const picked = scene.pick(
                    event.position
                );

                const index = picked?.id;

                if (

                    Number.isInteger(index)

                    && this.points[index] === picked.primitive

                    && this.points[index].show

                ) {

                    onPick(index);

                } else {

                    onPick(null);

                }

            },

            C.ScreenSpaceEventType.LEFT_CLICK

        );


        // 6. Rendering FPS measurement.

        let rendered = 0;

        let last = performance.now();

        scene.postRender.addEventListener(() => {

            rendered++;

            const now = performance.now();

            if (now - last >= 1000) {

                const fps =
                    rendered * 1000 / (now - last);

                text(
                    "ls-fps",
                    fps.toFixed(1)
                );

                rendered = 0;

                last = now;

            }

        });

        document.addEventListener(

            "visibilitychange",

            () => {

                rendered = 0;

                last = performance.now();

            }

        );


        // 7. Initial metadata.

        text(
            "ls-total",
            number(catalog.objectCount)
        );

        text(
            "ls-frames",
            number(catalog.frameCount)
        );

        text(
            "ls-step",
            `${catalog.stepSeconds}초`
        );

        text(
            "ls-size",
            `${(catalog.frameBytes / 1024).toFixed(1)} KiB`
        );

        text(
            "ls-source",
            `${catalog.source} · ${catalog.attribution}`
        );

        this.resetCamera();

    }


    // ============================================
    // Camera
    // ============================================

    resetCamera() {

        this.viewer.camera.setView({

            destination:
                this.C.Cartesian3.fromDegrees(

                    127,

                    25,

                    29000000

                )

        });

    }


    // ============================================
    // Apply Simulation Frame
    // ============================================

    applyFrame(index, values, loadMs) {

        const C = this.C;

        const utc = new Date(

            Date.parse(this.catalog.startUtc)

            + index

            * this.catalog.stepSeconds

            * 1000

        );

        const date = C.JulianDate.fromDate(utc);


        // TEME -> Pseudo-fixed rotation.

        C.Transforms.computeTemeToPseudoFixedMatrix(

            date,

            this.rotation

        );

        C.Matrix4.fromRotationTranslation(

            this.rotation,

            C.Cartesian3.ZERO,

            this.transform

        );

        this.collection.modelMatrix =
            this.transform;

        this.viewer.clock.currentTime = date;

        this.currentTime = index;


        // Update existing points.

        for (

            let i = 0;

            i < this.points.length;

            i++

        ) {

            const x = values[i * 3];

            const y = values[i * 3 + 1];

            const z = values[i * 3 + 2];

            const valid =

                Number.isFinite(x)

                && Number.isFinite(y)

                && Number.isFinite(z);

            this.valid[i] = valid ? 1 : 0;

            if (valid) {

                // C++ coordinates: km
                // Cesium coordinates: m

                C.Cartesian3.fromElements(

                    x * 1000,

                    y * 1000,

                    z * 1000,

                    this.position

                );

                this.points[i].position =
                    this.position;

            }

        }

        this.refreshVisibility();

        text(

            "ls-time",

            utc.toISOString()
                .replace(".000Z", "Z")

        );

        text(

            "ls-frame",

            `프레임 ${number(index + 1)} / ${number(this.catalog.frameCount)}`

        );

        text(

            "ls-fetch",

            `프레임 수신 ${loadMs.toFixed(1)}ms`

        );

    }


    // ============================================
    // Object Type Filtering
    // ============================================

    setFilter(type, enabled) {

        if (enabled) {

            this.enabled.add(type);

        } else {

            this.enabled.delete(type);

        }

        this.refreshVisibility();

    }


    refreshVisibility() {

        const counts = [0, 0, 0, 0];

        let valid = 0;

        let visible = 0;

        this.points.forEach(

            (point, index) => {

                const type =
                    this.catalog.objects[index].type;

                if (this.valid[index]) {

                    valid++;

                    counts[TYPES.indexOf(type)]++;

                }

                point.show = Boolean(

                    this.valid[index]

                    && this.enabled.has(type)

                );

                if (point.show) {

                    visible++;

                }

            }

        );

        text(
            "ls-valid",
            number(valid)
        );

        text(
            "ls-visible",
            number(visible)
        );

        text(
            "ls-invalid",
            number(this.points.length - valid)
        );

        [

            "PAYLOAD",

            "DEBRIS",

            "ROCKET",

            "UNKNOWN"

        ].forEach((id, index) => {

            text(

                `ls-count-${id}`,

                number(counts[index])

            );

        });

        this.showSelection(this.selected);

    }


    // ============================================
    // Selected Object Information
    // ============================================

    showSelection(index) {

        this.selected = index;

        if (

            index === null

            || !this.catalog.objects[index]

        ) {

            [

                "name",

                "id",

                "type",

                "altitude"

            ].forEach(key => {

                text(
                    `ls-selected-${key}`,
                    "--"
                );

            });

            return;

        }

        const object =
            this.catalog.objects[index];

        text(
            "ls-selected-name",
            object.name
        );

        text(
            "ls-selected-id",
            object.id
        );

        text(
            "ls-selected-type",
            LABELS[TYPES.indexOf(object.type)]
        );

        if (!this.valid[index]) {

            text(
                "ls-selected-altitude",
                "--"
            );

            return;

        }

        this.C.Matrix4.multiplyByPoint(

            this.transform,

            this.points[index].position,

            this.fixed

        );

        const cartographic =
            this.C.Cartographic.fromCartesian(
                this.fixed
            );

        text(

            "ls-selected-altitude",

            cartographic

                ? `${(cartographic.height / 1000).toFixed(2)} km`

                : "--"

        );

    }

}