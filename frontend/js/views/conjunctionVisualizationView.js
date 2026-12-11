const MAX_LINES = 200;
const MAX_TABLE_ROWS = 15;

const EARTH_RADIUS_KM = 6371;

const SHELL_EDGES = [

    0,
    500,
    1000,
    2000,
    10000,
    20000,
    36000,
    100000

];

const HEATMAP_COLUMNS = 36;
const HEATMAP_ROWS = 18;

const HEATMAP_COLORS = [

    "#eff6ff",
    "#bfdbfe",
    "#93c5fd",
    "#60a5fa",
    "#2563eb"

];


const byId = id =>
    document.getElementById(id);

const format = value =>
    value.toLocaleString("ko-KR");

const text = (id, value) => {

    byId(id).textContent = value ?? "--";

};


export class ConjunctionVisualizationView {

    constructor(orbitView, timeline, onSeek) {

        this.orbitView = orbitView;

        this.catalog = orbitView.catalog;

        this.timeline = timeline;

        this.C = orbitView.C;

        this.viewer = orbitView.viewer;

        this.onSeek = onSeek;

        this.pairs = [];

        this.currentIndex = null;

        this.idToIndex = new Map(

            this.catalog.objects.map(

                (object, index) => [
                    object.id,
                    index
                ]

            )

        );

        // 1. Initialize proximity line collection.

        this.lines = this.viewer.scene.primitives.add(

            new this.C.PolylineCollection()

        );

        this.linePool = [];


        // 2. Initialize timeline chart.

        if (!window.Chart) {

            throw new Error(
                "Chart.js를 불러오지 못했습니다."
            );

        }

        this.createTimelineChart();

        text(

            "cj-total",

            format(timeline.totalOccurrences)

        );


        // 3. Reusable Cartesian coordinate.

        this.fixed = new this.C.Cartesian3();

    }


    // ============================================
    // Timeline Chart
    // ============================================

    createTimelineChart() {

        const labels = this.timeline.frames.map(

            frame => {

                const date = new Date(

                    Date.parse(this.timeline.startUtc)

                    + frame.offsetSeconds * 1000

                );

                return date.toISOString()
                    .slice(11, 16);

            }

        );

        const values = this.timeline.frames.map(

            frame => frame.pairs

        );

        this.chart = new window.Chart(

            byId("cj-timeline-chart"),

            {

                type: "line",

                data: {

                    labels,

                    datasets: [{

                        label: "100km 이내 접근 쌍",

                        data: values,

                        borderColor: "#2563eb",

                        backgroundColor:
                            "rgba(37, 99, 235, 0.08)",

                        fill: true,

                        pointRadius: 0,

                        pointHitRadius: 8,

                        borderWidth: 1.5,

                        tension: 0

                    }]

                },

                options: {

                    responsive: true,

                    maintainAspectRatio: false,

                    animation: false,

                    interaction: {

                        mode: "nearest",

                        intersect: false,

                        axis: "x"

                    },

                    plugins: {

                        legend: {
                            display: false
                        }

                    },

                    scales: {

                        x: {

                            ticks: {
                                maxTicksLimit: 9
                            },

                            title: {

                                display: true,

                                text: "시각 (UTC)"

                            }

                        },

                        y: {

                            beginAtZero: true,

                            title: {

                                display: true,

                                text: "물체 쌍 수"

                            }

                        }

                    },

                    onClick: (

                        event,

                        _elements,

                        chart

                    ) => {

                        const points =
                            chart.getElementsAtEventForMode(

                                event,

                                "nearest",

                                {
                                    intersect: false,
                                    axis: "x"
                                },

                                false

                            );

                        if (points.length > 0) {

                            this.onSeek(
                                points[0].index
                            );

                        }

                    }

                }

            }

        );

    }


    // ============================================
    // Apply Proximity Frame
    // ============================================

    applyFrame(index, pairs, positions) {

        if (

            this.orbitView.currentTime !== index

        ) {

            throw new Error(
                "좌표 프레임과 접근 프레임이 일치하지 않습니다."
            );

        }

        for (const pair of pairs) {

            const a = this.idToIndex.get(pair.a);

            const b = this.idToIndex.get(pair.b);

            if (

                a === undefined

                || b === undefined

                || !this.orbitView.valid[a]

                || !this.orbitView.valid[b]

            ) {

                throw new Error(
                    "유효하지 않은 물체의 근접 접근 결과입니다."
                );

            }

        }

        this.currentIndex = index;

        this.pairs = pairs;

        text(

            "cj-current",

            format(pairs.length)

        );

        text(

            "cj-minimum",

            pairs.length

                ? `${pairs[0].distanceKm.toFixed(3)} km`

                : "--"

        );

        this.refreshPairs();

        this.updateDensity(positions);

        this.updateHeatmap(positions);

    }


    // ============================================
    // Distance and Object Type Filter
    // ============================================

    refreshPairs() {

        if (this.currentIndex === null) {

            return;

        }

        const threshold = Number(

            byId("cj-threshold").value

        );

        const filtered = [];

        let matched = 0;

        for (const pair of this.pairs) {

            // Records are already sorted by distance.

            if (pair.distanceKm > threshold) {

                break;

            }

            matched++;

            const a = this.idToIndex.get(pair.a);

            const b = this.idToIndex.get(pair.b);

            const first = this.orbitView.points[a];

            const second = this.orbitView.points[b];

            if (first.show && second.show) {

                filtered.push({

                    ...pair,

                    indexA: a,

                    indexB: b

                });

            }

        }

        text(
            "cj-matched",
            format(matched)
        );

        text(
            "cj-filtered",
            format(filtered.length)
        );

        this.updateLines(filtered);

        this.updateTable(filtered);

    }


    // ============================================
    // Render Proximity Lines
    // ============================================

    updateLines(pairs) {

        const C = this.C;

        const enabled =
            byId("cj-show-lines").checked;

        this.lines.modelMatrix =
            C.Matrix4.clone(

                this.orbitView.transform

            );

        this.lines.show = enabled;

        const count = enabled

            ? Math.min(MAX_LINES, pairs.length)

            : 0;

        while (this.linePool.length < count) {

            const line = this.lines.add({

                show: false,

                positions: [

                    new C.Cartesian3(0, 0, 0),

                    new C.Cartesian3(1, 0, 0)

                ],

                width: 2,

                material: C.Material.fromType(

                    "Color",

                    {

                        color: C.Color.fromCssColorString(
                            "#2563eb"
                        ).withAlpha(0.85)

                    }

                )

            });

            this.linePool.push(line);

        }

        for (let i = 0; i < this.linePool.length; i++) {

            const line = this.linePool[i];

            if (i >= count) {

                line.show = false;

                continue;

            }

            const pair = pairs[i];

            line.positions = [

                C.Cartesian3.clone(

                    this.orbitView.points[
                        pair.indexA
                    ].position

                ),

                C.Cartesian3.clone(

                    this.orbitView.points[
                        pair.indexB
                    ].position

                )

            ];

            line.show = true;

        }

        text(

            "cj-rendered",

            format(count)

        );

        this.viewer.scene.requestRender();

    }


    // ============================================
    // Proximity Table
    // ============================================

    objectCell(index) {

        const object =
            this.catalog.objects[index];

        const cell =
            document.createElement("td");

        const name =
            document.createElement("span");

        name.className = "cj-object-name";

        name.textContent = object.name;

        const identifier =
            document.createElement("span");

        identifier.className = "cj-object-id";

        identifier.textContent =
            `NORAD ${object.id}`;

        cell.append(name, identifier);

        return cell;

    }


    updateTable(pairs) {

        const body = byId("cj-pairs-body");

        const fragment =
            document.createDocumentFragment();

        const displayed = pairs.slice(

            0,

            MAX_TABLE_ROWS

        );

        if (displayed.length === 0) {

            const row =
                document.createElement("tr");

            const cell =
                document.createElement("td");

            cell.colSpan = 4;

            cell.textContent =
                "현재 조건에 해당하는 근접 물체 쌍이 없습니다.";

            row.append(cell);

            fragment.append(row);

        }

        for (const pair of displayed) {

            const row =
                document.createElement("tr");

            row.append(

                this.objectCell(pair.indexA),

                this.objectCell(pair.indexB)

            );

            const distance =
                document.createElement("td");

            distance.textContent =
                pair.distanceKm.toFixed(6);

            const action =
                document.createElement("td");

            const button =
                document.createElement("button");

            button.type = "button";

            button.className = "cj-focus";

            button.textContent = "보기";

            button.addEventListener(

                "click",

                () => this.focusPair(pair)

            );

            action.append(button);

            row.append(distance, action);

            fragment.append(row);

        }

        body.replaceChildren(fragment);

        text(

            "cj-list-note",

            `조건 충족 ${format(pairs.length)}쌍 중 `

            + `가까운 ${format(displayed.length)}쌍을 표시합니다.`

        );

    }


    // ============================================
    // Camera Focus
    // ============================================

    focusPair(pair) {

        const C = this.C;

        const a = C.Matrix4.multiplyByPoint(

            this.orbitView.transform,

            this.orbitView.points[
                pair.indexA
            ].position,

            new C.Cartesian3()

        );

        const b = C.Matrix4.multiplyByPoint(

            this.orbitView.transform,

            this.orbitView.points[
                pair.indexB
            ].position,

            new C.Cartesian3()

        );

        const sphere =
            C.BoundingSphere.fromPoints([a, b]);

        this.orbitView.showSelection(

            pair.indexA

        );

        this.viewer.camera.flyToBoundingSphere(

            sphere,

            {

                duration: 1.2,

                offset: new C.HeadingPitchRange(

                    0,

                    -Math.PI / 2,

                    Math.max(

                        300000,

                        sphere.radius * 5

                    )

                )

            }

        );

    }


    // ============================================
    // Radial Spatial Density
    // ============================================

    updateDensity(positions) {

        const counts = new Array(

            SHELL_EDGES.length - 1

        ).fill(0);

        let excluded = 0;

        let valid = 0;

        for (let i = 0; i < this.catalog.objectCount; i++) {

            if (!this.orbitView.valid[i]) {

                continue;

            }

            valid++;

            const radius = Math.hypot(

                positions[i * 3],

                positions[i * 3 + 1],

                positions[i * 3 + 2]

            );

            const altitude =
                radius - EARTH_RADIUS_KM;

            let found = false;

            for (let j = 0; j < counts.length; j++) {

                if (

                    altitude >= SHELL_EDGES[j]

                    && altitude < SHELL_EDGES[j + 1]

                ) {

                    counts[j]++;

                    found = true;

                    break;

                }

            }

            if (!found) {

                excluded++;

            }

        }

        const fragment =
            document.createDocumentFragment();

        let bestDensity = -1;

        let bestLabel = "--";

        for (let i = 0; i < counts.length; i++) {

            const lower = SHELL_EDGES[i];

            const upper = SHELL_EDGES[i + 1];

            const r1 = EARTH_RADIUS_KM + lower;

            const r2 = EARTH_RADIUS_KM + upper;

            const volume =

                4 * Math.PI / 3

                * (r2 ** 3 - r1 ** 3);

            // Objects per 10^9 cubic kilometers.

            const density =

                counts[i] / volume * 1e9;

            const label =

                `${format(lower)}–${format(upper)}`;

            if (

                counts[i] > 0

                && density > bestDensity

            ) {

                bestDensity = density;

                bestLabel = label + " km";

            }

            const row =
                document.createElement("tr");

            const values = [

                label,

                format(counts[i]),

                density.toFixed(3)

            ];

            values.forEach((value, index) => {

                const cell =
                    document.createElement("td");

                cell.textContent = value;

                if (index === 1) {

                    cell.className =
                        "cj-density-count";

                }

                row.append(cell);

            });

            fragment.append(row);

        }

        byId("cj-density-body")

            .replaceChildren(fragment);

        text(

            "cj-dense-shell",

            bestLabel

        );

        text(

            "cj-density-note",

            `*밀도 단위: 개/10억 km³ · 유효 물체 ${format(valid)}개 · `

            + `집계 범위 밖 ${format(excluded)}개`

        );

    }


    // ============================================
    // Angular Distribution Heatmap
    // ============================================

    updateHeatmap(positions) {

        const C = this.C;

        const canvas = byId("cj-heatmap");

        const context = canvas.getContext("2d");

        const bins = new Uint32Array(

            HEATMAP_ROWS * HEATMAP_COLUMNS

        );

        const position = new C.Cartesian3();

        let count = 0;

        for (let i = 0; i < this.catalog.objectCount; i++) {

            if (!this.orbitView.valid[i]) {

                continue;

            }

            C.Cartesian3.fromElements(

                positions[i * 3] * 1000,

                positions[i * 3 + 1] * 1000,

                positions[i * 3 + 2] * 1000,

                position

            );

            C.Matrix4.multiplyByPoint(

                this.orbitView.transform,

                position,

                this.fixed

            );

            const horizontal = Math.hypot(

                this.fixed.x,

                this.fixed.y

            );

            if (

                horizontal === 0

                && this.fixed.z === 0

            ) {

                continue;

            }

            const longitude =

                Math.atan2(

                    this.fixed.y,

                    this.fixed.x

                ) * 180 / Math.PI;

            const latitude =

                Math.atan2(

                    this.fixed.z,

                    horizontal

                ) * 180 / Math.PI;

            const column = Math.max(

                0,

                Math.min(

                    HEATMAP_COLUMNS - 1,

                    Math.floor(
                        (longitude + 180) / 10
                    )

                )

            );

            const row = Math.max(

                0,

                Math.min(

                    HEATMAP_ROWS - 1,

                    Math.floor(
                        (90 - latitude) / 10
                    )

                )

            );

            bins[

                row * HEATMAP_COLUMNS + column

            ]++;

            count++;

        }

        const maximum = Math.max(...bins);

        const cellWidth =
            canvas.width / HEATMAP_COLUMNS;

        const cellHeight =
            canvas.height / HEATMAP_ROWS;

        context.fillStyle = "#ffffff";

        context.fillRect(

            0,
            0,
            canvas.width,
            canvas.height

        );

        for (let row = 0; row < HEATMAP_ROWS; row++) {

            for (
                let column = 0;
                column < HEATMAP_COLUMNS;
                column++
            ) {

                const value = bins[

                    row * HEATMAP_COLUMNS + column

                ];

                if (value === 0) {

                    context.fillStyle = "#f8fafc";

                } else {

                    const ratio =

                        Math.log1p(value)

                        / Math.log1p(maximum);

                    const level = Math.min(

                        HEATMAP_COLORS.length - 1,

                        Math.floor(

                            ratio * HEATMAP_COLORS.length

                        )

                    );

                    context.fillStyle =
                        HEATMAP_COLORS[level];

                }

                context.fillRect(

                    column * cellWidth,

                    row * cellHeight,

                    cellWidth - 1,

                    cellHeight - 1

                );

            }

        }

        text(

            "cj-heatmap-note",

            `10° × 10° 방향 구간 · 집계 ${format(count)}개 · `

            + `최대 구간 ${format(maximum)}개 · 프레임별 로그 색상 척도. `

            + "면적 보정 밀도는 아닙니다."

        );

    }

}