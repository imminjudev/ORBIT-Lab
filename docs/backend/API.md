# ORBIT-Lab REST API

## 1. Overview

- Base URL: http://127.0.0.1:8080
- API Version: v1
- Content Type: application/json
- Error Type: application/problem+json
- Time Standard: UTC (ISO 8601)
- Report Schema Version: 1.0.0

## 2. System API

| Method | Endpoint | Description |
|---|---|---|
| GET | /api/v1/system/info | Application information |
| GET | /actuator/health | Application health |

## 3. Satellite API

| Method | Endpoint | Description |
|---|---|---|
| POST | /api/v1/satellites | Register satellite |
| GET | /api/v1/satellites | List satellites |
| GET | /api/v1/satellites/{noradId} | Get satellite |

Query parameters:

- keyword
- page
- size

Example request:

```json
{
    "noradId": 25544,
    "name": "ISS (ZARYA)",
    "internationalDesignator": "1998-067A"
}
```

## 4. Orbital Element API

| Method | Endpoint | Description |
|---|---|---|
| POST | /api/v1/orbital-elements | Register orbital element |
| GET | /api/v1/orbital-elements | List orbital elements |
| GET | /api/v1/orbital-elements/{id} | Get orbital element |
| GET | /api/v1/satellites/{noradId}/orbital-elements | Orbital history |
| GET | /api/v1/satellites/{noradId}/orbital-elements/latest | Latest orbital element |
| GET | /api/v1/satellites/{noradId}/orbital-elements/at-epoch | Historical orbital element |

Supported formats:

- TLE
- OMM

Query parameters:

- format
- page
- size
- epochUtc (at-epoch endpoint)

Example request:

```json
{
    "noradId": 25544,
    "orbitFormat": "OMM",
    "epochUtc": "2026-11-25T21:53:31.475904Z",
    "inclinationDeg": 51.6316,
    "eccentricity": 0.00074699,
    "raanDeg": 219.7524,
    "argumentOfPerigeeDeg": 65.5575,
    "meanAnomalyDeg": 294.6192,
    "meanMotionRevPerDay": 15.49587810,
    "bstar": 0.000090971066,
    "sourceName": "iss.csv",
    "rawData": "ISS (ZARYA),1998-067A,2026-11-25T21:53:31.475904,15.49587810,.00074699,51.6316,219.7524,65.5575,294.6192,0,U,25544,999,59682,.90971066E-4,.4667E-4,0"
}
```

OMM raw data must match the stored orbital parameters.

## 5. Astronomical Target API

| Method | Endpoint | Description |
|---|---|---|
| POST | /api/v1/astronomical-targets | Register target |
| GET | /api/v1/astronomical-targets | List targets |
| GET | /api/v1/astronomical-targets/{targetId} | Get target |

Query parameters:

- keyword
- targetType
- maximumMagnitude
- page
- size

Only one search filter may be used at a time.

Example request:

```json
{
    "targetId": "M31",
    "name": "Andromeda Galaxy",
    "targetType": "GALAXY",
    "rightAscensionDeg": 10.6847,
    "declinationDeg": 41.2690,
    "apparentMagnitude": 3.44
}
```

Supported engine target types:

- STAR
- GALAXY
- NEBULA
- OPEN_CLUSTER
- GLOBULAR_CLUSTER
- OTHER

The backend currently assumes ICRS coordinates.

## 6. Observation Station API

| Method | Endpoint | Description |
|---|---|---|
| POST | /api/v1/observation-stations | Register station |
| GET | /api/v1/observation-stations | List stations |
| GET | /api/v1/observation-stations/{id} | Get station |

Example request:

```json
{
    "name": "Sample Observatory",
    "latitudeDeg": 36.8151,
    "longitudeDeg": 127.1139,
    "altitudeKm": 0.0
}
```

## 7. Analysis API

| Method | Endpoint | Description |
|---|---|---|
| POST | /api/v1/analysis/jobs/astronomy | Submit astronomy analysis |
| GET | /api/v1/analysis/jobs | List analysis jobs |
| GET | /api/v1/analysis/jobs/{jobId} | Get job status |
| GET | /api/v1/analysis/jobs/{jobId}/result | Get analysis result |
| GET | /api/v1/analysis/results | List analysis results |

Example analysis request:

```json
{
    "orbitalElementIds": [1],
    "targetId": "M31",
    "observationStationId": 1,
    "earliestStartUtc": "2026-11-26T10:49:05Z",
    "latestEndUtc": "2026-11-26T10:50:05Z",
    "exposureSeconds": 20,
    "gapSeconds": 0,
    "exposureCount": 1,
    "fovShape": "circular",
    "diameterArcmin": 3600,
    "positionAngleDeg": 0,
    "satelliteAreaM2": 100,
    "reflectance": 0.3,
    "objective": "balanced",
    "strategy": "exhaustive",
    "searchStepSeconds": 5,
    "visibilityStepSeconds": 5,
    "crossingStepSeconds": 1,
    "brightnessStepSeconds": 1,
    "requireDarkSky": true,
    "limitingMagnitude": 8,
    "maxCandidates": 10000
}
```

Replace the resource IDs with existing database IDs.

### Supported objectives

- geometric
- brightness
- balanced

### Supported strategies

- exhaustive
- greedy

### Field of view

- circular: diameterArcmin
- rectangular: widthArcmin, heightArcmin

FOV dimensions are expressed in arcminutes at the API
boundary and converted to degrees for the C++ engine.

### Analysis job status

- PENDING
- RUNNING
- COMPLETED
- FAILED
- CANCELLED

Cancellation is represented in the domain model,
but a cancellation endpoint is not implemented.

A completed job may have no eligible observation
solution. Inspect result.optimization.solutionFound
to distinguish this case.

### Analysis restrictions

- Maximum analysis window: 7 days
- Maximum orbital element count: 1000
- Maximum exposure count: 1000
- Maximum search candidates: 10000
- TLE and OMM cannot be mixed in one job.
- Multiple orbital elements for one satellite are
  not allowed in one job.
- Analysis timestamps currently require whole seconds.
- Engine-specific limits may further restrict requests.

## 8. Analysis Result

The response contains:

- id
- jobId
- analysisType
- schemaVersion
- executionTimeMs
- createdAt
- result

The result object preserves the native engine report.

Major report sections:

- target
- observer
- request
- configuration
- expectedSatelliteIds
- crossingAnalysis
- baseline
- recommended
- optimization
- comparison
- recommendedSchedule
- performance
- quality

Missing numerical results may be represented as null.
Clients must not interpret null as zero.

The native engine execution time does not include
HTTP communication, database persistence, or all
Java-side processing.

## 9. Pagination

All paginated endpoints use zero-based page numbers.

- Default page: 0
- Default page size: 20
- Maximum page size: 100

Example response:

```json
{
    "content": [],
    "page": 0,
    "size": 20,
    "totalElements": 0,
    "totalPages": 0,
    "first": true,
    "last": true,
    "empty": true
}
```

## 10. HTTP Status Codes

| Status | Description |
|---|---|
| 200 | Successful retrieval |
| 201 | Resource created |
| 202 | Analysis job accepted |
| 400 | Invalid request |
| 404 | Resource not found |
| 405 | HTTP method not allowed |
| 409 | Resource conflict |
| 500 | Internal server error |
| 503 | Database unavailable |

## 11. Error Response

```json
{
    "type": "about:blank",
    "title": "Bad Request",
    "status": 400,
    "detail": "Request validation failed.",
    "errorCode": "VALIDATION_FAILED",
    "errors": [
        {
            "field": "noradId",
            "message": "must be greater than 0"
        }
    ],
    "timestamp": "2026-11-30T08:40:00Z",
    "requestId": "a9c179fe-8250-4685-8341-a8f6f95c7f12"
}
```

All application HTTP requests receive an X-Request-ID
response header.

Asynchronous analysis errors are represented by
the FAILED job status and errorMessage.

## 12. Current Limitations

- Authentication and authorization are not implemented.
- The API is intended for local research use.
- Job cancellation and automatic retry are not exposed.
- The native report may contain local file paths.
- Predicted interference does not represent measured
  astronomical image damage.