const BLUE = "#2563eb";
const GRAY = "#94a3b8";
const DARK = "#475569";

const byId = id => document.getElementById(id);


function format(value, digits = 2) {

    return Number.isFinite(value)

        ? value.toLocaleString("ko-KR", {

            maximumFractionDigits: digits,

            minimumFractionDigits: 0

        })

        : "--";

}


function unit(value, suffix, digits = 2) {

    return Number.isFinite(value)

        ? `${format(value, digits)}${suffix}`

        : "--";

}


function seconds(value) {

    return Number.isFinite(value)

        ? unit(value / 1000, "초", 3)

        : "--";

}


function count(value) {

    return unit(value, "개", 0);

}


function percent(value, digits = 2) {

    return unit(value, "%", digits);

}


function element(tag, value, className) {

    const node = document.createElement(tag);

    if (value !== undefined) {

        node.textContent = value;

    }

    if (className) {

        node.className = className;

    }

    return node;

}


function metrics(id, items) {

    const fragment = document.createDocumentFragment();

    for (const [label, value, note] of items) {

        const article = element("article");

        article.append(

            element("span", label),

            element("strong", value)

        );

        if (note) {

            article.append(element("small", note));

        }

        fragment.append(article);

    }

    byId(id).replaceChildren(fragment);

}


function details(id, rows) {

    const fragment = document.createDocumentFragment();

    for (const [label, value] of rows) {

        const row = element(
            "div",
            undefined,
            "rd-detail-row"
        );

        row.append(

            element("span", label),

            element("strong", value)

        );

        fragment.append(row);

    }

    byId(id).replaceChildren(fragment);

}


function table(id, headers, rows) {

    const node = element(
        "table",
        undefined,
        "rd-table"
    );

    const head = element("thead");

    const headerRow = element("tr");

    for (const title of headers) {

        const th = element("th", title);

        th.scope = "col";

        headerRow.append(th);

    }

    head.append(headerRow);

    const body = element("tbody");

    for (const values of rows) {

        const row = element("tr");

        for (const value of values) {

            const cell = element("td");

            if (value instanceof HTMLElement) {

                cell.append(value);

            } else {

                cell.textContent = value ?? "--";

            }

            row.append(cell);

        }

        body.append(row);

    }

    node.append(head, body);

    byId(id).replaceChildren(node);

}


function dataset(label, values, color = BLUE) {

    return {

        label,

        data: values.map(

            value => Number.isFinite(value)
                ? value
                : null

        ),

        borderColor: color,

        backgroundColor: color,

        borderWidth: 2,

        pointRadius: 3,

        tension: 0

    };

}


function findRequired(rows, predicate, label) {

    const value = rows.find(predicate);

    if (!value) {

        throw new Error(
            `${label} 연구 결과가 없습니다.`
        );

    }

    return value;

}


export class ResearchDashboardView {

    constructor() {

        this.charts = new Map();

        this.reports = null;

    }


    // ========================================
    // 1. Chart management
    // ========================================

    chart(id, type, labels, datasets, yTitle) {

        if (!window.Chart) {

            throw new Error(
                "Chart.js를 불러오지 못했습니다."
            );

        }

        this.charts.get(id)?.destroy();

        this.charts.delete(id);

        const chart = new window.Chart(

            byId(id),

            {

                type,

                data: {
                    labels,
                    datasets
                },

                options: {

                    responsive: true,

                    maintainAspectRatio: false,

                    animation: false,

                    plugins: {

                        legend: {
                            display: datasets.length > 1
                        }

                    },

                    scales: {

                        y: {

                            beginAtZero: true,

                            title: {

                                display: true,

                                text: yTitle

                            }

                        }

                    }

                }

            }

        );

        this.charts.set(id, chart);

    }


    clear() {

        for (const chart of this.charts.values()) {

            chart.destroy();

        }

        this.charts.clear();

        this.reports = null;

        byId("rd-overview").replaceChildren();

        byId("rd-content").hidden = true;

    }


    // ========================================
    // 2. Research source status
    // ========================================

    renderSources(sources) {

        table(

            "rd-source-table",

            ["단계", "연구 내용", "보고서 상태", "원본"],

            sources.map(source => {

                let link = "--";

                if (source.available) {

                    link = element("a", "JSON 보기");

                    link.href = source.url;

                    link.target = "_blank";

                    link.rel = "noopener noreferrer";

                }

                return [

                    `Step ${source.id.toUpperCase()}`,

                    source.title,

                    source.status,

                    link

                ];

            })

        );

    }


    // ========================================
    // 3. Main dashboard
    // ========================================

    render(reports) {

        this.reports = reports;

        const r = reports;

        const objects = r["70"].objects;

        const propagation = findRequired(

            r["70"].optimized,

            row => row.workers === 12,

            "12스레드 궤도 전파"

        );

        const collision = findRequired(

            r["72"].datasets,

            row => row.objects === objects,

            "전체 물체 근접 접근"

        );

        const rendering = findRequired(

            r["76"].comparison,

            row => row.objects === objects,

            "전체 물체 렌더링"

        );

        const optimization = findRequired(

            r["78"].results,

            row =>

                row.fovDiameterDeg === 1

                && row.sampleStepSeconds === 1

                && row.algorithm === "exhaustive",

            "1도 시야 최적화"

        );

        metrics("rd-overview", [

            [

                "실제 우주 물체",

                count(objects),

                "Space-Track GP 데이터셋"

            ],

            [

                "초당 궤도 전파 처리량",

                unit(
                    propagation.medianStatesPerSecond,
                    "회/s",
                    0
                ),

                "12스레드 · 반복 측정 중앙값"

            ],

            [

                "공간 해싱 속도 향상",

                unit(
                    collision.hashSpeedupVsBruteForce,
                    "배"
                ),

                "3개 검증 프레임 비교"

            ],

            [

                "거리 비교 감소율",

                percent(
                    collision.hashReductionPercent,
                    5
                ),

                "25개 프레임"

            ],

            [

                "대규모 렌더링 성능",

                unit(rendering.primitiveFps, " FPS"),

                "PointPrimitive · 고정 해상도"

            ],

            [

                "관측 간섭 노출 감소율",

                percent(
                    optimization.affectedExposureReductionPercent
                ),

                "1° 시야 · 1초 샘플 · 전수 탐색"

            ]

        ]);

        // Show containers before Chart.js calculates sizes.

        byId("rd-content").hidden = false;

        this.renderPropagation(r["70"], r["74"]);

        this.renderAccuracy(r["71"], r["71b"]);

        this.renderCollision(r["72"], r["73"], r["75"]);

        this.renderRendering(r["76"]);

        this.renderAstronomy(r["77"]);

        this.renderOptimization(

            r["78"],

            Number(byId("rd-sample-step").value)

        );

    }


    // ========================================
    // 4. Orbital propagation
    // ========================================

    renderPropagation(report, coordinates) {

        const rows = [...report.optimized]
            .sort((a, b) => a.workers - b.workers);

        const best = rows.reduce(

            (a, b) =>

                a.medianPropagationMs
                    <= b.medianPropagationMs

                    ? a
                    : b

        );

        metrics("rd-propagation-metrics", [

            [

                "전체 전파 시도",

                format(

                    coordinates.validStates
                    + coordinates.invalidStates,

                    0

                ),

                "24시간 · 60초 간격"

            ],

            [

                "최저 궤도 전파 시간",

                seconds(best.medianPropagationMs),

                `${best.workers}스레드`

            ],

            [

                "최적화 시간 감소율",

                percent(report.timeReductionPercent),

                "기존 엔진 대비"

            ],

            [

                "병렬처리 속도 향상",

                unit(best.speedupVsOneWorker, "배"),

                "1스레드 대비"

            ],

            [

                "최대 Working Set",

                unit(best.peakWorkingSetMiB, " MiB"),

                "해당 스레드 조건"

            ],

            [

                "전파 실패 상태",

                format(coordinates.invalidStates, 0),

                "전체 24시간 샘플"

            ]

        ]);

        const labels = rows.map(
            row => `${row.workers}스레드`
        );

        this.chart(

            "rd-propagation-chart",

            "bar",

            labels,

            [dataset(

                "전파 시간",

                rows.map(row => row.medianPropagationMs)

            )],

            "실행 시간 (ms)"

        );

        this.chart(

            "rd-propagation-speedup",

            "line",

            labels,

            [

                dataset(

                    "실제 속도 향상",

                    rows.map(row => row.speedupVsOneWorker)

                ),

                dataset(

                    "이론적 선형 향상",

                    rows.map(row => row.workers),

                    GRAY

                )

            ],

            "속도 향상 (배)"

        );

        table(

            "rd-propagation-table",

            [

                "스레드",

                "전파 시간(ms)",

                "전체 시간(ms)",

                "평균 프레임(ms)",

                "P99(ms)",

                "Working Set(MiB)",

                "병렬 효율"

            ],

            rows.map(row => [

                row.workers,

                format(row.medianPropagationMs, 3),

                format(row.medianTotalElapsedMs, 3),

                format(row.medianMeanFrameMs, 3),

                format(row.medianP99FrameMs, 3),

                format(row.peakWorkingSetMiB),

                percent(row.parallelEfficiencyPercent)

            ])

        );

    }


    // ========================================
    // 5. Accuracy validation
    // ========================================

    renderAccuracy(reference, precise) {

        const full = reference.fullDataset;

        const errors = full.positionErrorMeters;

        details("rd-reference-accuracy", [

            [

                "비교 대상",

                count(full.objects)

            ],

            [

                "전체 및 상세 비교 시도",

                format(reference.totalComparedSamples, 0)

            ],

            [

                "전체 데이터셋 공동 성공 샘플",

                format(full.jointlySuccessfulSamples, 0)

            ],

            [

                "전체 데이터셋 위치 RMSE",

                unit(errors.rmse * 1000, " mm", 6)

            ],

            [

                "전체 데이터셋 최대 위치 차이",

                unit(errors.max * 1000, " mm", 6)

            ],

            [

                "상태 코드 일치율",

                percent(full.statusAgreementPercent)

            ],

            [

                "전체 데이터셋 허용 오차 초과",

                format(full.outsideTolerance, 0)

            ]

        ]);

        const error = precise.positionError;

        details("rd-precise-accuracy", [

            [

                "비교 대상",

                count(precise.objects)

            ],

            [

                "비교 샘플",

                format(precise.comparedSamples, 0)

            ],

            [

                "평균 위치 오차",

                unit(error.meanMeters, " m", 3)

            ],

            [

                "위치 RMSE",

                unit(error.rmseMeters, " m", 3)

            ],

            [

                "P95 위치 오차",

                unit(error.p95Meters, " m", 3)

            ],

            [

                "최대 위치 오차",

                unit(error.maxMeters, " m", 3)

            ],

            [

                "정밀 궤도 좌표계",

                precise.preciseOrbitFrame

            ]

        ]);

    }


    // ========================================
    // 6. Collision screening
    // ========================================

    renderCollision(report, parallel, validation) {

        const rows = [...report.datasets]
            .sort((a, b) => a.objects - b.objects);

        const full = rows.at(-1);

        const workers = [...parallel.scaling]
            .sort((a, b) => a.workers - b.workers);

        const best = findRequired(

            workers,

            row => row.workers === parallel.bestWorkerCount,

            "최고 병렬처리 성능"

        );

        metrics("rd-collision-metrics", [

            [

                "이론적 전체 물체 쌍",

                unit(full.theoreticalPairsPerFrame, "쌍", 0),

                "전체 카탈로그 기준"

            ],

            [

                "공간 해싱 속도 향상",

                unit(full.hashSpeedupVsBruteForce, "배"),

                "동일 3개 프레임"

            ],

            [

                "거리 비교 감소율",

                percent(full.hashReductionPercent, 5),

                "25개 프레임"

            ],

            [

                "24시간 근접 접근 계산",

                seconds(best.medianComputeMs),

                `${best.workers}스레드 · 1,441개 프레임`

            ],

            [

                "병렬처리 속도 향상",

                unit(best.speedup, "배"),

                "1스레드 대비"

            ],

            [

                "검증된 근접 접근 샘플",

                format(validation.verifiedPairOccurrences, 0),

                "같은 물체 쌍의 반복 탐지 포함"

            ]

        ]);

        this.chart(

            "rd-collision-chart",

            "line",

            rows.map(row => format(row.objects, 0)),

            [dataset(

                "공간 해싱 속도 향상",

                rows.map(row => row.hashSpeedupVsBruteForce)

            )],

            "전수 비교 대비 (배)"

        );

        this.chart(

            "rd-parallel-chart",

            "line",

            workers.map(row => `${row.workers}스레드`),

            [

                dataset(

                    "실제 속도 향상",

                    workers.map(row => row.speedup)

                ),

                dataset(

                    "이론적 선형 향상",

                    workers.map(row => row.workers),

                    GRAY

                )

            ],

            "속도 향상 (배)"

        );

        table(

            "rd-collision-table",

            [

                "물체 수",

                "All-Pairs(ms)",

                "Grid(ms)",

                "Hash(ms)",

                "Hash 속도 향상",

                "거리 비교 감소율"

            ],

            rows.map(row => [

                format(row.objects, 0),

                format(row.bruteForceAuditMs, 3),

                format(row.gridAuditMs, 3),

                format(row.hashAuditMs, 3),

                unit(row.hashSpeedupVsBruteForce, "배"),

                percent(row.hashReductionPercent, 5)

            ])

        );

    }


    // ========================================
    // 7. Rendering performance
    // ========================================

    renderRendering(report) {

        const rows = [...report.comparison]
            .sort((a, b) => a.objects - b.objects);

        const full = rows.at(-1);

        const labels = rows.map(
            row => format(row.objects, 0)
        );

        const entityRows = rows.map(row =>

            findRequired(

                report.scaling,

                result =>

                    result.method === "Entity"

                    && result.count === row.objects

                    && !result.lines,

                "Entity 성능"

            )

        );

        const primitiveRows = rows.map(row =>

            findRequired(

                report.scaling,

                result =>

                    result.method === "PointPrimitive"

                    && result.count === row.objects

                    && !result.lines,

                "PointPrimitive 성능"

            )

        );

        metrics("rd-rendering-metrics", [

            [

                "Entity 평균 FPS 중앙값",

                format(full.entityFps),

                `${count(full.objects)} 물체`

            ],

            [

                "PointPrimitive 평균 FPS 중앙값",

                format(full.primitiveFps),

                `${count(full.objects)} 물체`

            ],

            [

                "FPS 향상 비율",

                unit(full.fpsRatio, "배"),

                "전체 물체 기준"

            ],

            [

                "CPU 호출 시간 비율",

                unit(full.cpuTimeRatio, "배"),

                "Entity / PointPrimitive"

            ],

            [

                "연결선 포함 FPS",

                format(report.lineComparison.withLinesFps),

                `${report.settings.lineCount}개 연결선`

            ],

            [

                "전체 실험 횟수",

                unit(report.experimentCount, "회", 0),

                "조건별 반복 측정"

            ]

        ]);

        this.chart(

            "rd-rendering-chart",

            "bar",

            labels,

            [

                dataset(

                    "Entity",

                    rows.map(row => row.entityFps),

                    GRAY

                ),

                dataset(

                    "PointPrimitive",

                    rows.map(row => row.primitiveFps)

                )

            ],

            "FPS"

        );

        this.chart(

            "rd-rendering-cpu-chart",

            "bar",

            labels,

            [

                dataset(

                    "Entity",

                    entityRows.map(

                        row => row.medianCpuSubmissionMs

                    ),

                    GRAY

                ),

                dataset(

                    "PointPrimitive",

                    primitiveRows.map(

                        row => row.medianCpuSubmissionMs

                    )

                )

            ],

            "CPU 측 경과 시간 (ms)"

        );

        table(

            "rd-rendering-table",

            [

                "렌더링 방식",

                "물체 수",

                "연결선",

                "FPS",

                "P95(ms)",

                "P99(ms)",

                "JS Heap(MiB)"

            ],

            report.scaling.map(row => [

                row.method,

                format(row.count, 0),

                row.lines ? "ON" : "OFF",

                format(row.medianFps),

                format(row.medianP95FrameMs, 3),

                format(row.medianP99FrameMs, 3),

                format(row.maximumObservedJsHeapMiB)

            ])

        );

        const env = report.environment;

        byId("rd-rendering-environment").textContent =

            `CesiumJS ${env.cesiumVersion} · `

            + `${env.canvasWidth} × ${env.canvasHeight} · `

            + `GPU: ${env.gpuRenderer ?? "--"} · `

            + "브라우저 루프 측정 결과이며 "

            + "순수 GPU 실행 시간은 아닙니다.";

    }


    // ========================================
    // 8. Astronomy interference
    // ========================================

    renderAstronomy(report) {

        const summary = report.engineSummary;

        const rows = report.results

            .filter(row => row.objects === summary.objects)

            .sort(

                (a, b) => a.fovDiameterDeg - b.fovDiameterDeg

            );

        metrics("rd-astronomy-metrics", [

            [

                "분석 물체",

                count(summary.objects),

                "전체 데이터셋"

            ],

            [

                "전체 궤도 상태 평가 대상",

                format(summary.objects * summary.frames, 0),

                "1초 샘플링"

            ],

            [

                "계산 시간",

                seconds(summary.computeMs),

                `${summary.workers}스레드`

            ],

            [

                "관측 대상",

                report.target.id,

                report.target.name

            ],

            [

                "관측 시간",

                unit(report.durationSeconds / 60, "분"),

                report.observer.name

            ],

            [

                "시야 및 물체 규모 실험",

                unit(report.experimentCount, "개 조건", 0),

                "기하학적 간섭 평가"

            ]

        ]);

        const labels = rows.map(
            row => `${row.fovDiameterDeg}°`
        );

        this.chart(

            "rd-astronomy-chart",

            "bar",

            labels,

            [dataset(

                "간섭 노출 비율",

                rows.map(row => row.affectedExposurePercent)

            )],

            "간섭 탐지 노출 비율 (%)"

        );

        this.chart(

            "rd-recall-chart",

            "line",

            labels,

            [

                dataset(

                    "5초 간격",

                    rows.map(

                        row => row.step5sExposureRecallPercent

                    )

                ),

                dataset(

                    "10초 간격",

                    rows.map(

                        row => row.step10sExposureRecallPercent

                    ),

                    GRAY

                )

            ],

            "1초 기준 재현율 (%)"

        );

        table(

            "rd-astronomy-table",

            [

                "시야 지름",

                "진입 샘플",

                "고유 물체",

                "간섭 노출",

                "간섭 비율",

                "불완전 커버리지"

            ],

            rows.map(row => [

                `${row.fovDiameterDeg}°`,

                format(row.fovHitOccurrences, 0),

                count(row.uniqueInterferingObjects),

                `${row.affectedExposures} / ${row.exposureCount}`,

                percent(row.affectedExposurePercent),

                `${row.incompleteCoverageExposures} / ${row.exposureCount}`

            ])

        );

    }


    // ========================================
    // 9. Schedule optimization
    // ========================================

    renderOptimization(report, sampleStep) {

        const rows = report.results.filter(

            row => row.sampleStepSeconds === sampleStep

        );

        const exact = rows

            .filter(row => row.algorithm === "exhaustive")

            .sort(

                (a, b) => a.fovDiameterDeg - b.fovDiameterDeg

            );

        const greedy = exact.map(row =>

            findRequired(

                rows,

                result =>

                    result.algorithm === "greedy"

                    && result.fovDiameterDeg === row.fovDiameterDeg,

                "Greedy 최적화 결과"

            )

        );

        const oneDegree = findRequired(

            exact,

            row => row.fovDiameterDeg === 1,

            "1도 관측 시야"

        );

        metrics("rd-optimization-metrics", [

            [

                "시작 시간 후보",

                count(report.candidateCount),

                `${report.searchStepSeconds}초 간격`

            ],

            [

                "간섭 노출 감소율 (1°)",

                percent(
                    oneDegree.affectedExposureReductionPercent
                ),

                `${sampleStep}초 간격으로 최적화`

            ],

            [

                "추천 시작 지연 (1°)",

                unit(oneDegree.startOffsetSeconds, "초", 0),

                oneDegree.recommendedStartUtc

            ],

            [

                "기존 간섭 노출 (1°)",

                `${oneDegree.baselineAffectedExposures} / ${report.exposureCount}`,

                "기존 일정"

            ],

            [

                "최적화 간섭 노출 (1°)",

                `${oneDegree.referenceAffectedExposures} / ${report.exposureCount}`,

                "1초 참조 데이터로 재평가"

            ],

            [

                "전수 탐색 시간 (1°)",

                unit(oneDegree.medianSearchMs, " ms", 6),

                `${report.repetitions}회 측정 중앙값`

            ]

        ]);

        this.chart(

            "rd-optimization-chart",

            "bar",

            exact.map(row => `${row.fovDiameterDeg}°`),

            [

                dataset(

                    "기존 일정",

                    exact.map(

                        row => row.baselineAffectedExposures

                    ),

                    GRAY

                ),

                dataset(

                    "Exhaustive",

                    exact.map(

                        row => row.referenceAffectedExposures

                    )

                ),

                dataset(

                    "Greedy",

                    greedy.map(

                        row => row.referenceAffectedExposures

                    ),

                    DARK

                )

            ],

            "간섭 탐지 노출 구간 수"

        );

        table(

            "rd-optimization-table",

            [

                "시야",

                "알고리즘",

                "기존",

                "최적화",

                "감소율",

                "탐색 후보",

                "탐색(ms)",

                "1초 기준 최적",

                "미탐지 노출"

            ],

            rows.map(row => [

                `${row.fovDiameterDeg}°`,

                row.algorithm === "exhaustive"

                    ? "Exhaustive"

                    : "Greedy",

                row.baselineAffectedExposures,

                row.referenceAffectedExposures,

                percent(row.affectedExposureReductionPercent),

                row.evaluatedCandidates,

                format(row.medianSearchMs, 6),

                row.matchesReferenceGridOptimum

                    ? "일치"

                    : "불일치",

                row.missedAffectedExposures

            ])

        );

    }

}