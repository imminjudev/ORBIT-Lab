function parseUtc(value) {
    if (typeof value !== "string" || !value) {
        return null;
    }

    const timestamp = Date.parse(value);
    return Number.isFinite(timestamp) ? timestamp : null;
}

function validNumber(value) {
    return Number.isFinite(value) ? value : null;
}

function createInterval(startUtc, endUtc) {
    const start = parseUtc(startUtc);
    const end = parseUtc(endUtc);

    if (start === null || end === null || end <= start) {
        return null;
    }

    return {
        start,
        end,
        durationSeconds: (end - start) / 1000
    };
}

function createSchedule(schedule) {
    if (!schedule) return null;

    return {
        startUtc: schedule.startUtc ?? null,
        endUtc: schedule.endUtc ?? null,
        exposureCount: validNumber(schedule.exposureCount),
        totalExposureSeconds: validNumber(schedule.totalExposureSeconds),
        observationEligible: schedule.observationEligible ?? null,
        completeCoverage: schedule.completeCoverage ?? null,
        interval: createInterval(
            schedule.startUtc,
            schedule.endUtc
        )
    };
}

function createExposure(exposure) {
    exposure = exposure ?? {};

    return {
        exposureIndex: exposure.exposureIndex ?? null,
        exposureId: exposure.exposureId ?? null,
        targetId: exposure.targetId ?? null,
        startUtc: exposure.startUtc ?? null,
        endUtc: exposure.endUtc ?? null,
        durationSeconds: validNumber(exposure.durationSeconds),
        interval: createInterval(
            exposure.startUtc,
            exposure.endUtc
        )
    };
}

function createTimeRange(baseline, recommended, exposures) {
    const intervals = [
        baseline?.interval,
        recommended?.interval,
        ...exposures.map(exposure => exposure.interval)
    ].filter(Boolean);

    if (intervals.length === 0) return null;

    let start = intervals[0].start;
    let end = intervals[0].end;

    intervals.forEach(interval => {
        start = Math.min(start, interval.start);
        end = Math.max(end, interval.end);
    });

    return {
        start,
        end,
        duration: end - start
    };
}

function createTicks(range, divisions = 4) {
    if (!range || range.duration <= 0) return [];

    return Array.from(
        { length: divisions + 1 },
        (_, index) => ({
            position: index / divisions * 100,
            timestamp: Math.round(
                range.start +
                range.duration * index / divisions
            )
        })
    );
}

export function calculateIntervalPosition(interval, range) {
    if (!interval || !range || range.duration <= 0) {
        return null;
    }

    const left = (interval.start - range.start)
        / range.duration * 100;

    const width = (interval.end - interval.start)
        / range.duration * 100;

    return { left, width };
}

export function createScheduleData(report) {
    const baseline = createSchedule(report?.baseline);
    const recommended = createSchedule(report?.recommended);

    const hasExposureData = Array.isArray(
        report?.recommendedSchedule
    );

    const exposures = hasExposureData
        ? report.recommendedSchedule.map(createExposure)
        : [];

    exposures.sort((a, b) =>
        (a.interval?.start ?? Infinity) -
        (b.interval?.start ?? Infinity)
    );

    const range = createTimeRange(
        baseline,
        recommended,
        exposures
    );

    let calculatedDelaySeconds = null;

    if (baseline?.interval && recommended?.interval) {
        calculatedDelaySeconds =
            (recommended.interval.start -
                baseline.interval.start) / 1000;
    }

    return {
        baseline,
        recommended,
        exposures,
        hasExposureData,
        range,
        ticks: createTicks(range),
        solutionFound: report?.optimization?.solutionFound ?? null,
        recommendedDelaySeconds: validNumber(
            report?.comparison?.recommendedDelaySeconds
        ),
        calculatedDelaySeconds,
        invalidExposureCount: exposures.filter(
            exposure => !exposure.interval
        ).length
    };
}

export function formatTimelineUtc(timestamp) {
    if (!Number.isFinite(timestamp)) return "--";

    return new Date(timestamp)
        .toISOString()
        .replace("T", " ")
        .replace("Z", "");
}