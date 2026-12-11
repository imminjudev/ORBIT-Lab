import {
    createScheduleData,
    calculateIntervalPosition,
    formatTimelineUtc
} from "../models/scheduleModel.js";

import {
    formatNumber,
    formatUnit,
    formatSeconds,
    formatUtc
} from "../models/resultModel.js";

const $ = id => document.getElementById(id);

function setText(id, value) {
    $(id).textContent = value ?? "--";
}

function createCell(value) {
    const cell = document.createElement("td");
    cell.textContent = value ?? "--";
    return cell;
}

function renderSummary(data) {
    setText(
        "schedule-baseline-start",
        formatUtc(data.baseline?.startUtc)
    );

    setText(
        "schedule-recommended-start",
        formatUtc(data.recommended?.startUtc)
    );

    setText(
        "schedule-delay",
        formatSeconds(data.recommendedDelaySeconds)
    );

    setText(
        "schedule-exposure-count",
        formatUnit(data.recommended?.exposureCount, "회", 0)
    );

    setText(
        "schedule-total-exposure",
        formatSeconds(data.recommended?.totalExposureSeconds)
    );

    setText(
        "schedule-total-window",
        formatSeconds(
            data.recommended?.interval?.durationSeconds
        )
    );

    setText(
        "schedule-calculated-delay",
        formatSeconds(data.calculatedDelaySeconds)
    );
}

function renderNotice(data) {
    const messages = [];

    if (data.solutionFound === false) {
        messages.push(
            "관측 조건을 만족하는 추천 일정을 찾지 못했습니다."
        );
    }

    if (!data.baseline?.interval) {
        messages.push("기존 관측 일정의 유효한 시간 정보가 없습니다.");
    }

    if (!data.recommended?.interval) {
        messages.push("추천 관측 일정의 유효한 시간 정보가 없습니다.");
    }

    if (!data.hasExposureData) {
        messages.push("개별 추천 노출 데이터가 제공되지 않았습니다.");
    }

    if (data.hasExposureData && data.exposures.length === 0) {
        messages.push("제공된 개별 추천 노출 구간이 없습니다.");
    }

    if (data.invalidExposureCount > 0) {
        messages.push(
            `유효하지 않은 노출 시간 구간: ${data.invalidExposureCount}개`
        );
    }

    const expectedCount = data.recommended?.exposureCount;

    if (data.hasExposureData &&
        Number.isFinite(expectedCount) &&
        expectedCount !== data.exposures.length) {
        messages.push(
            "보고서의 노출 횟수와 개별 노출 데이터 개수가 일치하지 않습니다."
        );
    }

    const notice = $("schedule-notice");

    notice.textContent = messages.join("\n");
    notice.hidden = messages.length === 0;
}

function createTimelineBar(interval, range, className, label) {
    const position = calculateIntervalPosition(interval, range);

    if (!position) return null;

    const bar = document.createElement("div");

    bar.className = `schedule-bar ${className}`;
    bar.style.left = `${position.left}%`;
    bar.style.width = `${position.width}%`;

    const description = [
        label,
        `시작: ${formatTimelineUtc(interval.start)} UTC`,
        `종료: ${formatTimelineUtc(interval.end)} UTC`,
        `지속 시간: ${formatSeconds(interval.durationSeconds)}`
    ].join("\n");

    bar.title = description;

    return bar;
}

function renderAxis(data) {
    const axis = $("schedule-time-axis");
    const fragment = document.createDocumentFragment();

    data.ticks.forEach((tick, index) => {
        const marker = document.createElement("div");
        const label = document.createElement("span");

        marker.className = "schedule-tick";
        marker.style.left = `${tick.position}%`;

        if (index === 0) {
            marker.classList.add("schedule-tick-first");
        }

        if (index === data.ticks.length - 1) {
            marker.classList.add("schedule-tick-last");
        }

        label.textContent = formatTimelineUtc(tick.timestamp);

        marker.appendChild(label);
        fragment.appendChild(marker);
    });

    axis.replaceChildren(fragment);
}

function createGridLines(data) {
    const fragment = document.createDocumentFragment();

    data.ticks.forEach(tick => {
        const line = document.createElement("div");

        line.className = "schedule-grid-line";
        line.style.left = `${tick.position}%`;

        fragment.appendChild(line);
    });

    return fragment;
}

function renderScheduleTrack(id, schedule, range, data, className) {
    const track = $(id);

    track.replaceChildren(createGridLines(data));

    if (!schedule?.interval) {
        const empty = document.createElement("span");

        empty.className = "schedule-empty";
        empty.textContent = "일정 데이터 없음";

        track.appendChild(empty);
        return;
    }

    const bar = createTimelineBar(
        schedule.interval,
        range,
        className,
        "전체 관측 일정"
    );

    if (bar) {
        track.appendChild(bar);
    }
}

function renderExposureTrack(data) {
    const track = $("schedule-exposure-track");

    track.replaceChildren(createGridLines(data));

    const validExposures = data.exposures.filter(
        exposure => exposure.interval
    );

    if (validExposures.length === 0) {
        const empty = document.createElement("span");

        empty.className = "schedule-empty";
        empty.textContent = "노출 구간 데이터 없음";

        track.appendChild(empty);
        return;
    }

    const fragment = document.createDocumentFragment();

    validExposures.forEach(exposure => {
        const label =
            `노출 ID: ${exposure.exposureId ?? "--"}`;

        const bar = createTimelineBar(
            exposure.interval,
            data.range,
            "schedule-bar-exposure",
            label
        );

        if (bar) {
            fragment.appendChild(bar);
        }
    });

    track.appendChild(fragment);
}

function renderTimeline(data) {
    const timeline = $("schedule-timeline");

    timeline.hidden = !data.range;

    if (!data.range) {
        $("schedule-time-axis").replaceChildren();
        $("schedule-baseline-track").replaceChildren();
        $("schedule-recommended-track").replaceChildren();
        $("schedule-exposure-track").replaceChildren();

        setText("schedule-range-start", "--");
        setText("schedule-range-end", "--");
        return;
    }

    setText(
        "schedule-range-start",
        `${formatTimelineUtc(data.range.start)} UTC`
    );

    setText(
        "schedule-range-end",
        `${formatTimelineUtc(data.range.end)} UTC`
    );

    renderAxis(data);

    renderScheduleTrack(
        "schedule-baseline-track",
        data.baseline,
        data.range,
        data,
        "schedule-bar-baseline"
    );

    renderScheduleTrack(
        "schedule-recommended-track",
        data.recommended,
        data.range,
        data,
        "schedule-bar-recommended"
    );

    renderExposureTrack(data);
}

function renderExposureTable(data) {
    const body = $("schedule-exposure-body");
    const fragment = document.createDocumentFragment();

    if (data.exposures.length === 0) {
        const row = document.createElement("tr");
        const cell = createCell("표시할 추천 노출 일정이 없습니다.");

        cell.colSpan = 6;
        row.appendChild(cell);
        fragment.appendChild(row);
    }

    data.exposures.forEach(exposure => {
        const row = document.createElement("tr");

        const values = [
            exposure.exposureIndex,
            exposure.exposureId,
            exposure.targetId,
            formatUtc(exposure.startUtc),
            formatUtc(exposure.endUtc),
            formatSeconds(exposure.durationSeconds)
        ];

        values.forEach(value => {
            row.appendChild(createCell(value));
        });

        fragment.appendChild(row);
    });

    body.replaceChildren(fragment);

    const count = data.hasExposureData
        ? `${formatNumber(data.exposures.length, 0)}개`
        : "--";

    setText(
        "schedule-exposure-table-count",
        `추천 노출 구간: ${count}`
    );
}

export function renderResultSchedule(report) {
    const section = $("observation-schedule");

    section.hidden = report == null;

    if (report == null) return;

    const data = createScheduleData(report);

    renderSummary(data);
    renderNotice(data);
    renderTimeline(data);
    renderExposureTable(data);
}