# ORBIT-Lab Backend

## 1. Technology Stack

| Component | Technology |
|---|---|
| Language | Java 21 |
| Framework | Spring Boot 4 |
| Architecture | MVC and layered architecture |
| Database | MySQL 8 |
| ORM | Spring Data JPA / Hibernate |
| JSON | Jackson 3 |
| Build | Maven Wrapper |
| Native Engine | C++ / CMake |
| Testing | JUnit / MockMvc / Java HttpClient |

## 2. Backend Packages

```text
com.orbitlab.backend/
├── config/
├── controller/
├── dto/
│   ├── request/
│   └── response/
├── engine/
│   ├── input/
│   └── report/
├── exception/
├── filter/
├── mapper/
├── model/
│   ├── entity/
│   └── enums/
├── repository/
├── service/
│   ├── impl/
│   └── job/
└── util/
```

## 3. Database

Database name: orbitlab

Tables:

- satellites
- orbital_elements
- astronomical_targets
- observation_stations
- analysis_jobs
- analysis_results

Schema file:

backend/src/main/resources/db/schema/V001__initial_schema.sql

Hibernate schema validation is enabled.

Schema initialization is currently performed manually.

## 4. Environment Variables

| Variable | Description |
|---|---|
| DB_URL | MySQL JDBC URL |
| DB_USERNAME | Database username |
| DB_PASSWORD | Database password |
| ORBITLAB_PROJECT_ROOT | Project root directory |
| ORBITLAB_ENGINE_EXECUTABLE | Native executable path |
| ORBITLAB_ENGINE_WORKSPACE | Engine workspace directory |
| ORBITLAB_JOBS_ENABLED | Enable analysis job scheduler |

Database credentials must not be committed to Git.

Persistent Windows user environment variables are
intended only for local development convenience.

## 5. Build Native Engine

Run from the project root:

```powershell
cmake --build engine/build --config Release
```

Expected executable:

engine/build/Release/astronomy_report_engine.exe

## 6. Build Backend

```powershell
cd backend

.\mvnw.cmd clean package
```

The backend tests require the local MySQL database,
the initialized schema, and the native C++ executable.

## 7. Run Backend

```powershell
cd backend

$env:ORBITLAB_JOBS_ENABLED = "true"

.\mvnw.cmd spring-boot:run
```

Default server:

http://127.0.0.1:8080

The scheduler is disabled by default.

## 8. Analysis Processing

1. Receive REST API request.
2. Validate request and database references.
3. Create a PENDING analysis job.
4. Claim the job using a database write lock.
5. Change job status to RUNNING.
6. Generate orbital and astronomical input files.
7. Execute the native C++ engine.
8. Validate and parse the JSON report.
9. Persist the analysis result.
10. Change job status to COMPLETED.

If execution fails, the worker marks the job FAILED.

Result persistence and the COMPLETED state transition
are performed within the same database transaction.

## 9. Engine Configuration

- Process invocation: Java ProcessBuilder
- Default process timeout: 120 seconds
- Output format: JSON
- Report schema version: 1.0.0
- Maximum report size: 16 MiB
- Execution mode: sequential job processing

Generated files are stored under:

backend/target/engine-runs/

Maven clean removes these temporary files.
Persisted reports remain in MySQL.

## 10. Logging

HTTP requests are identified using X-Request-ID.

Background analysis operations are identified by job ID.

Request logging records:

- HTTP method
- HTTP response status
- Request execution time
- Request identifier

SQL parameter binding logs are disabled by default.

## 11. Test Coverage

| Test Class | Test Count |
|---|---:|
| BackendApplicationTests | 1 |
| DatabaseConnectionTest | 10 |
| DatabaseEntityTest | 8 |
| RepositoryTest | 13 |
| DTOValidationTest | 16 |
| ServiceLayerTest | 14 |
| ControllerTest | 12 |
| EngineIntegrationTest | 9 |
| AstronomyReportParserTest | 13 |
| AnalysisJobWorkerTest | 5 |
| ExceptionHandlingTest | 12 |
| BackendIntegrationTest | 7 |
| Total | 120 |

The actual count is determined by the Maven test report.
If SystemServiceTest is present, its tests are additional.

## 12. Reference Analysis

Reference input:

- Satellite: ISS
- NORAD ID: 25544
- Target: Andromeda Galaxy
- Exposure: 20 seconds
- FOV diameter: 60 degrees
- Optimization: balanced / exhaustive

Reference results from the verified Step 48 API run:

| Metric | Result |
|---|---:|
| Baseline geometric overlap | 14.25 s |
| Recommended geometric overlap | 0.00 s |
| Baseline interference percentage | 71.25% |
| Recommended interference percentage | 0.00% |
| Geometric reduction | 100% |
| Objective improvement | 77.11% |
| Recommended delay | 15 s |
| Evaluated candidates | 9 |
| Native engine execution | 0.385 ms |

The results describe one controlled simulation case.
They do not establish general optimization effectiveness.

## 13. Known Limitations

- Approximate celestial coordinate transformations.
- Sampling-based interference detection.
- Lambertian brightness approximation.
- Assumed satellite photometric properties.
- No authentication or authorization.
- No automatic retry or crash recovery.
- No public cancellation endpoint.
- No automatic workspace cleanup policy.
- Limited CSV input format support.
- Partial report schema validation.
- TLE parameter consistency validation is incomplete.
- Production deployment has not been validated.

## 14. Release Scope

Phase 6 provides the local research backend.

Frontend development and full application integration
are scheduled for subsequent phases.