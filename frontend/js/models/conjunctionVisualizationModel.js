const BASE =
    "/api/v1/visualization/conjunction";

const RECORD_BYTES = 16;

const MAX_FRAME_PAIRS = 200000;


async function request(path, signal) {

    const response = await fetch(

        BASE + path,

        {
            cache: "no-store",
            signal
        }

    );

    if (!response.ok) {

        throw new Error(
            `근접 접근 API 오류 (HTTP ${response.status})`
        );

    }

    return response;

}


export async function loadConjunctionTimeline(

    catalog,

    signal

) {

    const response = await request(

        "/timeline",

        signal

    );

    const data = await response.json();

    if (

        data.datasetSha256 !== catalog.datasetSha256

        || data.startUtc !== catalog.startUtc

        || data.objects !== catalog.objectCount

        || data.frameCount !== catalog.frameCount

        || data.stepSeconds !== catalog.stepSeconds

        || data.thresholdKm !== 100

        || data.recordBytes !== RECORD_BYTES

        || data.encoding !== "int32-int32-float64-le"

        || !Array.isArray(data.frames)

        || data.frames.length !== catalog.frameCount

    ) {

        throw new Error(
            "근접 접근 데이터와 좌표 데이터가 일치하지 않습니다."
        );

    }

    let total = 0;

    for (let i = 0; i < data.frames.length; i++) {

        const frame = data.frames[i];

        if (

            frame.index !== i

            || frame.offsetSeconds !== i * catalog.stepSeconds

            || !Number.isInteger(frame.pairs)

            || frame.pairs < 0

            || frame.pairs > MAX_FRAME_PAIRS

        ) {

            throw new Error(
                "잘못된 근접 접근 프레임 정보입니다."
            );

        }

        if (

            frame.pairs === 0

                ? frame.minimumDistanceKm !== null

                : (
                    !Number.isFinite(frame.minimumDistanceKm)
                    || frame.minimumDistanceKm < 0
                    || frame.minimumDistanceKm > 100
                )

        ) {

            throw new Error(
                "최소 접근 거리 정보가 올바르지 않습니다."
            );

        }

        total += frame.pairs;

    }

    if (total !== data.totalOccurrences) {

        throw new Error(
            "전체 접근 탐지 횟수가 일치하지 않습니다."
        );

    }

    return data;

}


export async function loadConjunctionFrame(

    timeline,

    index,

    signal

) {

    if (

        !Number.isInteger(index)

        || index < 0

        || index >= timeline.frameCount

    ) {

        throw new Error(
            "잘못된 근접 접근 프레임 번호입니다."
        );

    }

    const response = await request(

        `/frames/${index}`,

        signal

    );

    const buffer =
        await response.arrayBuffer();

    const count =
        timeline.frames[index].pairs;

    if (

        buffer.byteLength !== count * RECORD_BYTES

    ) {

        throw new Error(
            "근접 접근 바이너리 크기 오류"
        );

    }

    const reader = new DataView(buffer);

    const pairs = new Array(count);

    let previousDistance = -1;

    for (let i = 0; i < count; i++) {

        const offset = i * RECORD_BYTES;

        const a = reader.getInt32(offset, true);

        const b = reader.getInt32(offset + 4, true);

        const distance = reader.getFloat64(

            offset + 8,

            true

        );

        if (

            a <= 0

            || a >= b

            || !Number.isFinite(distance)

            || distance < 0

            || distance > timeline.thresholdKm

            || distance < previousDistance

        ) {

            throw new Error(
                "근접 접근 기록이 올바르지 않습니다."
            );

        }

        previousDistance = distance;

        pairs[i] = {

            a,

            b,

            distanceKm: distance

        };

    }

    if (

        count > 0

        && Math.abs(

            pairs[0].distanceKm

            - timeline.frames[index].minimumDistanceKm

        ) > 1e-9

    ) {

        throw new Error(
            "최소 접근 거리 불일치"
        );

    }

    return pairs;

}