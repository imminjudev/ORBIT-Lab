import {
    createResultChartData,
    hasChartData,
    formatChartValue
} from "../models/resultChartModel.js";

const charts = new Map();

const COLORS = {
    primary: "#2563eb",
    secondary: "#94a3b8",
    light: "#cbd5e1",
    grid: "#e2e8f0",
    text: "#475569"
};

const CHART_CONFIGS = [
    {
        key: "geometric",
        canvasId: "geometric-chart",
        summaryId: "geometric-chart-summary",
        colors: [COLORS.secondary, COLORS.primary]
    },
    {
        key: "brightness",
        canvasId: "brightness-chart",
        summaryId: "brightness-chart-summary",
        colors: [COLORS.secondary, COLORS.primary]
    },
    {
        key: "candidates",
        canvasId: "candidate-chart",
        summaryId: "candidate-chart-summary",
        colors: [COLORS.secondary, COLORS.primary, COLORS.light]
    },
    {
        key: "performance",
        canvasId: "performance-chart",
        summaryId: "performance-chart-summary",
        colors: [
            COLORS.primary,
            COLORS.primary,
            COLORS.primary,
            COLORS.secondary
        ]
    }
];

function createBarChart(canvas, data, colors) {
    const yScale = {
        beginAtZero: true,
        grid: {
            color: COLORS.grid
        },
        ticks: {
            color: COLORS.text,
            callback: value => formatChartValue(value, data.unit)
        },
        title: {
            display: true,
            text: data.unit,
            color: COLORS.text
        }
    };

    if (data.max !== null) {
        yScale.max = data.max;
    }

    if (data.integer) {
        yScale.ticks.precision = 0;
    }

    return new window.Chart(canvas, {
        type: "bar",
        data: {
            labels: data.labels,
            datasets: [{
                data: data.values,
                backgroundColor: colors,
                borderWidth: 0,
                borderRadius: 4,
                maxBarThickness: 64
            }]
        },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            animation: false,
            locale: "ko-KR",
            scales: {
                x: {
                    grid: {
                        display: false
                    },
                    ticks: {
                        color: COLORS.text,
                        autoSkip: false,
                        maxRotation: 30
                    }
                },
                y: yScale
            },
            plugins: {
                legend: {
                    display: false
                },
                tooltip: {
                    displayColors: false,
                    callbacks: {
                        label: context =>
                            formatChartValue(
                                context.raw,
                                data.unit
                            )
                    }
                }
            }
        }
    });
}

export function destroyResultCharts() {
    charts.forEach(chart => chart.destroy());
    charts.clear();
}

function renderSummary(element, data) {
    const fragment = document.createDocumentFragment();

    data.labels.forEach((label, index) => {
        const item = document.createElement("div");
        const title = document.createElement("span");
        const value = document.createElement("strong");

        title.textContent = label;
        value.textContent = formatChartValue(
            data.values[index],
            data.unit
        );

        item.append(title, value);
        fragment.appendChild(item);
    });

    element.replaceChildren(fragment);
}

function renderChart(config, data) {
    const canvas = document.getElementById(config.canvasId);
    const summary = document.getElementById(config.summaryId);
    const wrapper = canvas.parentElement;

    renderSummary(summary, data);

    if (!hasChartData(data.values)) {
        wrapper.hidden = true;
        return;
    }

    wrapper.hidden = false;

    const chart = createBarChart(
        canvas,
        data,
        config.colors
    );

    charts.set(config.canvasId, chart);
}

export function renderResultCharts(report) {
    destroyResultCharts();

    const section = document.getElementById("result-charts");
    const error = document.getElementById("chart-error");

    section.hidden = report == null;
    error.hidden = true;
    error.textContent = "";

    if (report == null) return;

    const chartData = createResultChartData(report);

    if (typeof window.Chart !== "function") {
        CHART_CONFIGS.forEach(config => {
            const canvas = document.getElementById(config.canvasId);
            const summary = document.getElementById(config.summaryId);

            canvas.parentElement.hidden = true;
            renderSummary(summary, chartData[config.key]);
        });

        error.textContent =
            "Chart.js를 불러오지 못했습니다. 인터넷 연결을 확인해 주세요.";

        error.hidden = false;
        return;
    }

    const failures = [];

    CHART_CONFIGS.forEach(config => {
        try {
            renderChart(config, chartData[config.key]);
        } catch (error) {
            const canvas = document.getElementById(config.canvasId);

            window.Chart.getChart(canvas)?.destroy();
            canvas.parentElement.hidden = true;

            failures.push(config.key);
            console.error("차트 생성 실패:", config.key, error);
        }
    });

    if (failures.length > 0) {
        error.textContent =
            `일부 차트의 생성에 실패했습니다: ${failures.join(", ")}`;

        error.hidden = false;
    }
}