const BASE =
    "/api/v1/visualization/large-scale";

const TYPES = new Set([

    "PAYLOAD",

    "DEBRIS",

    "ROCKET BODY",

    "UNKNOWN"

]);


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
            `시각화 API 오류 (HTTP ${response.status})`
        );

    }

    return response;

}


export async function loadCatalog(signal) {

    const response = await request(
        "/catalog",
        signal
    );

    const data = await response.json();

    if (

        data.referenceFrame !== "TEME"

        || data.positionUnit !== "km"

        || data.encoding !== "float64-le-xyz"

        || !Number.isInteger(data.objectCount)

        || data.objectCount < 2

        || data.objectCount > 100000

        || !Array.isArray(data.objects)

        || data.objects.length !== data.objectCount

        || data.frameCount !== 1441

        || data.stepSeconds !== 60

        || data.durationSeconds !== 86400

        || data.frameBytes !== data.objectCount * 24

        || !Number.isFinite(Date.parse(data.startUtc))

    ) {

        throw new Error(
            "지원하지 않는 좌표 데이터 형식입니다."
        );

    }

    const ids = new Set();

    for (const object of data.objects) {

        if (

            !Number.isInteger(object.id)

            || object.id <= 0

            || ids.has(object.id)

            || typeof object.name !== "string"

            || !TYPES.has(object.type)

        ) {

            throw new Error(
                "물체 식별 정보가 올바르지 않습니다."
            );

        }

        ids.add(object.id);

    }

    return data;

}


export async function loadFrame(

    catalog,

    index,

    signal

) {

    if (

        !Number.isInteger(index)

        || index < 0

        || index >= catalog.frameCount

    ) {

        throw new Error(
            "프레임 범위 오류"
        );

    }

    const response = await request(

        `/frames/${index}`,

        signal

    );

    const buffer =
        await response.arrayBuffer();

    if (

        buffer.byteLength !== catalog.frameBytes

    ) {

        throw new Error(
            "좌표 파일 크기 오류"
        );

    }

    const littleEndian = new Uint8Array(

        new Uint16Array([1]).buffer

    )[0] === 1;

    if (littleEndian) {

        return new Float64Array(buffer);

    }

    const reader = new DataView(buffer);

    return Float64Array.from(

        {
            length: buffer.byteLength / 8
        },

        (_, i) => reader.getFloat64(i * 8, true)

    );

}