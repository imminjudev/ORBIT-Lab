# ORBIT-Lab System Architecture

## 1. Architecture Overview

ORBIT-Lab은 과학 계산 엔진과 웹 애플리케이션을
분리한 계층형 시스템으로 구성됩니다.

C++ 엔진은 계산을 담당하고, Java 백엔드는
데이터 관리 및 계산 요청을 처리합니다.

JavaScript 프론트엔드는 분석 결과를
사용자가 해석할 수 있도록 시각화합니다.

```mermaid
flowchart TB
    User["사용자"]

    subgraph Presentation
        UI["HTML / CSS"]
        Controller["JavaScript Controller"]
        View["JavaScript View"]
        Model["JavaScript Model"]
        Cesium["CesiumJS"]
        Chart["Chart.js"]
    end

    subgraph Application
        REST["REST Controller"]
        Service["Service"]
        Repository["JPA Repository"]
    end

    subgraph ScientificComputing
        Engine["C++ Engine"]
        SGP4["SGP4"]
        Spatial["Spatial Hash"]
        Parallel["ThreadPool"]
        Astronomy["Astronomy Analysis"]
    end

    Database[("MySQL")]
    Binary[("Binary Dataset")]
    Reports[("Research Reports")]

    User --> UI
    UI --> Controller
    Controller --> Model
    Controller --> View
    Model --> REST
    View --> Cesium
    View --> Chart

    REST --> Service
    Service --> Repository
    Repository --> Database

    Service --> Engine
    Engine --> SGP4
    Engine --> Spatial
    Engine --> Parallel
    Engine --> Astronomy

    Engine --> Binary
    Service --> Binary
    Service --> Reports
```

## 2. Design Principles

### Separation of Concerns

과학 계산, 데이터 관리 및 사용자 인터페이스의
책임을 분리합니다.

### Modularity

궤도 전파, 좌표 변환, 공간 탐색,
천문 관측 분석 기능을 독립 모듈로 구성합니다.

### Reproducibility

연구 데이터와 실험 결과의 출처 및
SHA-256 체크섬을 기록합니다.

### Performance

공간 분할, 병렬처리, 캐싱 및 프레임 단위
데이터 처리를 이용하여 계산 비용을 줄입니다.

### Data Integrity

계산 실패와 데이터 누락을 정상적인
계산 결과로 처리하지 않습니다.

---

## 3. C++ Engine Architecture

### 3.1 Module Structure

| Module | Responsibility |
|---|---|
| core | 벡터 연산 및 시간 처리 |
| satellite | 위성 정보와 궤도 요소 파싱 |
| propagation | SGP4 궤도 전파 |
| coordinates | 좌표계 변환 |
| observation | 관측소 및 위성 통과 분석 |
| conjunction | 근접 접근 및 최근접 거리 분석 |
| optimization | 공간 탐색, 캐싱, 병렬처리 |
| astronomy | 천문 관측 간섭 및 일정 최적화 |
| large-scale | 대규모 연구 실험 실행 |

```mermaid
flowchart TB
    Input["TLE / OMM"]

    Input --> Parser["TLEParser / OMMParser"]
    Parser --> Propagator["SGP4Propagator"]
    Propagator --> State["SatelliteState"]

    State --> Transform["CoordinateTransform"]
    State --> Conjunction["Conjunction Analysis"]
    State --> Spatial["Spatial Search"]

    Transform --> Observer["Observation Analysis"]
    Transform --> Astronomy["Astronomy Analysis"]

    Conjunction --> Report["Analysis Report"]
    Spatial --> Report

    Astronomy --> Schedule["Schedule Optimization"]
    Schedule --> Report
```

### 3.2 Orbital Propagation Class Diagram

다음 클래스 다이어그램은 전체 클래스 중
핵심 데이터 흐름에 관련된 클래스만 나타냅니다.

```mermaid
classDiagram

    class TLE
    class OMM

    class TLEParser
    class OMMParser

    class SGP4Propagator {
        -elsetrec record_
        -int noradId_
        -bool initialized_
        +initialize(OMM)
        +initialize(TLE)
        +propagate(time)
        +propagateMinutes(minutes)
        +getEpoch()
        +isInitialized()
    }

    class SatelliteState

    class Vector3 {
        +getX()
        +getY()
        +getZ()
    }

    class TimeUtils {
        +parseISO8601()
        +toISO8601()
        +toJulianDate()
    }

    class CoordinateTransform

    TLEParser ..> TLE : parses
    OMMParser ..> OMM : parses

    SGP4Propagator ..> TLE : initializes
    SGP4Propagator ..> OMM : initializes

    SGP4Propagator ..> TimeUtils
    SGP4Propagator ..> SatelliteState : returns

    SatelliteState *-- Vector3 : position and velocity

    CoordinateTransform ..> Vector3
```

SGP4Propagator는 궤도 요소를 사용하여 초기화되며,
지정된 UTC 시각의 위성 위치와 속도를 계산합니다.

SGP4 수학 모델 자체는 외부 라이브러리를 사용하고,
ORBIT-Lab에서 데이터 파싱, 모델 연동, 상태 관리,
대규모 실행 구조 및 검증 기능을 구현합니다.

### 3.3 Spatial Search and Parallel Processing

```mermaid
classDiagram

    class SpatialPoint

    class CellCoordinate

    class SpatialSearchResult

    class CellCoordinateHash

    class SpatialGrid3D

    class SpatialHash3D {
        -double cellSizeKm_
        -vector points_
        -CellMap cells_
        +getCellSizeKm()
        +getCellCoordinate(position)
        +getStatistics()
        +getHashStatistics()
        +queryRadius(center, radiusKm)
        +findPairs(radiusKm)
    }

    class ThreadPool {
        +submit(task)
        +waitIdle()
        +shutdown()
        +getStatistics()
    }

    class SGP4Propagator

    SpatialHash3D *-- SpatialPoint
    SpatialHash3D ..> CellCoordinate
    SpatialHash3D ..> CellCoordinateHash
    SpatialHash3D ..> SpatialSearchResult

    SpatialGrid3D ..> SpatialPoint
    SpatialGrid3D ..> SpatialSearchResult
```

ThreadPool과 SGP4Propagator는 대규모 실행 프로그램에서
공간 탐색 모듈과 함께 사용됩니다.

SpatialHash3D 자체가 ThreadPool을 소유하는
구조는 아닙니다.

### 3.4 Astronomy Analysis Class Diagram

```mermaid
classDiagram

    class AstronomicalTarget
    class Observer
    class FieldOfView
    class SGP4Propagator

    class TargetVisibilityAnalyzer
    class FOVCrossingRefiner
    class FOVCrossingAnalysisResult

    class FOVCrossingAnalyzer {
        +getConfig()
        +evaluate()
        +analyze()
    }

    class ExposureInterferenceAnalyzer {
        +analyze()
        +findUnobstructedIntervals()
    }

    class BrightnessInterferenceAnalyzer

    class ObservationScheduleScorer

    class ObservationScheduleOptimizer {
        +getConfig()
        +optimize()
        +strategyToString()
    }

    class ObservationOptimizationResult

    class AstronomyReportGenerator {
        +getConfig()
        +generate()
    }

    class AstronomyInterferenceReport

    FOVCrossingAnalyzer ..> AstronomicalTarget
    FOVCrossingAnalyzer ..> Observer
    FOVCrossingAnalyzer ..> FieldOfView
    FOVCrossingAnalyzer ..> SGP4Propagator

    FOVCrossingAnalyzer *-- TargetVisibilityAnalyzer
    FOVCrossingAnalyzer *-- FOVCrossingRefiner

    FOVCrossingAnalyzer ..> FOVCrossingAnalysisResult
    ExposureInterferenceAnalyzer ..> FOVCrossingAnalysisResult

    ObservationScheduleOptimizer *-- ObservationScheduleScorer
    ObservationScheduleOptimizer ..> FOVCrossingAnalysisResult
    ObservationScheduleOptimizer ..> ObservationOptimizationResult

    AstronomyReportGenerator ..> ObservationScheduleOptimizer
    AstronomyReportGenerator ..> AstronomyInterferenceReport
```

이 다이어그램은 핵심 클래스와 주요 의존성을
보여주기 위한 축약된 구조입니다.

---

## 4. Large-Scale Engine Architecture

대규모 연구 실험은 일반 웹 분석 기능과 별도의
실행 프로그램으로 구성됩니다.

| Executable | Purpose |
|---|---|
| large_scale_engine | 대규모 궤도 전파 |
| accuracy_engine | 위치 및 속도 비교용 바이너리 생성 |
| collision_benchmark_engine | 공간 탐색 성능 비교 |
| parallel_collision_engine | 병렬 근접 접근 분석 |
| astronomy_benchmark_engine | 대규모 천문 관측 간섭 분석 |

모든 실행 프로그램은 orbit_core 정적 라이브러리를
공통으로 사용합니다.

```mermaid
flowchart TB

    CORE["orbit_core"]

    CORE --> E1["large_scale_engine"]
    CORE --> E2["accuracy_engine"]
    CORE --> E3["collision_benchmark_engine"]
    CORE --> E4["parallel_collision_engine"]
    CORE --> E5["astronomy_benchmark_engine"]

    E1 --> A["Position Binary"]
    E2 --> B["Accuracy States"]
    E3 --> C["Benchmark CSV"]
    E4 --> D["Proximity Pair Binary"]
    E5 --> F["FOV Hit CSV"]

    A --> V["Research Validation"]
    B --> V
    C --> V
    D --> V
    F --> V

    V --> R["JSON / CSV Reports"]
```

### 4.1 Parallel Processing Strategy

대규모 궤도 전파와 근접 접근 분석은
서로 다른 병렬화 전략을 사용합니다.

궤도 전파 실험에서는 물체의 계산 작업을
여러 Worker에 분배합니다.

병렬 근접 접근 분석에서는 서로 다른 시간 프레임의
궤도 전파와 공간 탐색을 동시에 처리합니다.

```mermaid
flowchart TB

    A["Initialized SGP4 Catalog"]

    A --> B["Bounded Batch of Frames"]

    B --> W1["Worker 1"]
    B --> W2["Worker 2"]
    B --> W3["Worker 3"]
    B --> WN["Worker N"]

    W1 --> R1["Frame Result"]
    W2 --> R2["Frame Result"]
    W3 --> R3["Frame Result"]
    WN --> RN["Frame Result"]

    R1 --> M["Chronological Result Merge"]
    R2 --> M
    R3 --> M
    RN --> M

    M --> O["Binary / CSV Export"]
```

병렬 근접 접근 실험에서는 최대 12개 프레임을
한 묶음으로 처리합니다.

전체 프레임의 계산 결과를 메모리에 유지하지 않고
시간순으로 출력하여 메모리 증가를 제한합니다.

---

## 5. Backend Architecture

Spring Boot는 REST API를 제공하며
MySQL 데이터 관리, C++ 실행 프로그램 연동 및
연구 파일 조회를 담당합니다.

### 5.1 Layered MVC Structure

```mermaid
flowchart LR

    Client["HTTP Client"]

    Client --> Controller["REST Controller"]
    Controller --> Service["Service"]

    Service --> Repository["Repository"]
    Repository --> DB[("MySQL")]

    Service --> Engine["C++ Process"]
    Service --> Files[("Local Binary / JSON")]

    Engine --> Service
    Files --> Service

    Service --> Controller
    Controller --> Client
```

| Layer | Responsibility |
|---|---|
| Controller | HTTP 요청 및 응답 처리 |
| Service | 업무 로직 및 실행 프로그램 연동 |
| Repository | 데이터베이스 접근 |
| Entity | 영속성 데이터 모델 |
| DTO | API 요청 및 응답 데이터 |

### 5.2 Analysis Job Lifecycle

```mermaid
stateDiagram-v2

    [*] --> PENDING
    PENDING --> RUNNING
    PENDING --> CANCELLED

    RUNNING --> COMPLETED
    RUNNING --> FAILED

    COMPLETED --> [*]
    FAILED --> [*]
    CANCELLED --> [*]
```

위 상태도는 주요 작업 상태를 나타낸 개념도이며,
취소 기능의 구체적인 허용 조건은 API 구현을 따릅니다.

천문 관측 분석 작업은 비동기 실행되며,
클라이언트는 작업 상태 및 결과를 조회합니다.

### 5.3 Main API Groups

| API | Responsibility |
|---|---|
| /api/v1/system/info | 시스템 정보 |
| /api/v1/satellites | 위성 정보 |
| /api/v1/orbital-elements | 궤도 요소 |
| /api/v1/astronomical-targets | 천체 정보 |
| /api/v1/observation-stations | 관측소 정보 |
| /api/v1/analysis/jobs | 분석 작업 |
| /api/v1/analysis/results | 분석 결과 |
| /api/v1/trajectory | 위성 궤적 |
| /api/v1/visualization/large-scale | 대규모 좌표 |
| /api/v1/visualization/conjunction | 근접 접근 결과 |
| /api/v1/research/reports/{step} | 연구 보고서 |

### 5.4 Research File Services

```mermaid
classDiagram

    class LargeScaleVisualizationController {
        +catalog()
        +frame(index)
    }

    class LargeScaleVisualizationService {
        +catalog()
        +frame(index)
    }

    class ConjunctionVisualizationController {
        +timeline()
        +frame(index)
    }

    class ConjunctionVisualizationService {
        +timeline()
        +frame(index)
    }

    class ResearchDashboardController {
        +report(step)
    }

    class ResearchDashboardService {
        +getReport(step)
    }

    LargeScaleVisualizationController --> LargeScaleVisualizationService

    ConjunctionVisualizationController --> ConjunctionVisualizationService

    ResearchDashboardController --> ResearchDashboardService
```

대용량 바이너리는 MySQL에 저장하지 않고
로컬 파일에서 필요한 부분만 읽습니다.

연구 보고서 API는 허용된 보고서 번호에
대해서만 파일을 반환합니다.

---

## 6. Frontend MVC Architecture

프론트엔드는 Vanilla JavaScript ES Modules를
기반으로 MVC 구조를 구성합니다.

```mermaid
flowchart TB

    User["사용자"]
    Controller["Controller"]
    Model["Model"]
    View["View"]

    API["REST API"]
    Cesium["CesiumJS"]
    Chart["Chart.js"]
    DOM["HTML DOM"]

    User --> Controller
    Controller --> Model
    Model --> API
    API --> Model
    Model --> Controller
    Controller --> View

    View --> DOM
    View --> Cesium
    View --> Chart

    DOM --> User
```

### Model

REST API 요청과 응답 데이터 검증을 담당합니다.

### View

HTML 요소, 그래프, 3D 지도 및
분석 결과의 표현을 담당합니다.

### Controller

사용자 입력, 화면 상태, 비동기 요청 및
Model과 View의 연결을 담당합니다.

### Main Components

| Page | Controller |
|---|---|
| 대시보드 | dashboardController.js |
| 대규모 궤도 시각화 | largeScaleVisualizationController.js |
| 렌더링 성능 평가 | renderingBenchmarkController.js |
| 연구 성과 대시보드 | researchDashboardController.js |

---

## 7. Program Flowcharts

### 7.1 Orbital Propagation

```mermaid
flowchart TD

    A([Start]) --> B["Load orbital elements"]

    B --> C{"Valid input?"}

    C -->|No| D["Report input error"]
    D --> Z([End])

    C -->|Yes| E["Initialize SGP4"]

    E --> F["Select timestamp"]

    F --> G["Propagate orbital state"]

    G --> H{"Propagation successful?"}

    H -->|Yes| I["Save position and velocity"]

    H -->|No| J["Record failed state"]

    I --> K{"More states?"}
    J --> K

    K -->|Yes| F

    K -->|No| L["Export results"]

    L --> Z
```

### 7.2 Spatial Hash Proximity Screening

```mermaid
flowchart TD

    A([Start]) --> B["Load valid positions"]

    B --> C["Calculate spatial cell coordinates"]

    C --> D["Build hash table"]

    D --> E["Select next object"]

    E --> F["Search relevant neighboring cells"]

    F --> G["Generate unique candidate pairs"]

    G --> H["Calculate Euclidean distance"]

    H --> I{"Within search radius?"}

    I -->|Yes| J["Save proximity pair"]

    I -->|No| K{"More candidates?"}

    J --> K

    K -->|Yes| H

    K -->|No| L{"More objects?"}

    L -->|Yes| E

    L -->|No| M["Export proximity results"]

    M --> Z([End])
```

### 7.3 Astronomy Interference Analysis

```mermaid
flowchart TD

    A([Start]) --> B["Load observer and target"]

    B --> C["Calculate target and solar altitude"]

    C --> D{"Observation eligible?"}

    D -->|No| E["Record ineligible timestamp"]

    D -->|Yes| F["Propagate satellite position"]

    F --> G{"Valid state?"}

    G -->|No| H["Record missing coverage"]

    G -->|Yes| I["Calculate satellite direction"]

    I --> J{"Above horizon and within FOV?"}

    J -->|Yes| K["Record interference sample"]

    J -->|No| L["No interference detected"]

    E --> M{"More evaluations?"}
    H --> M
    K --> M
    L --> M

    M -->|Yes| C

    M -->|No| N["Evaluate exposure intervals"]

    N --> O["Export interference report"]

    O --> Z([End])
```

### 7.4 Observation Schedule Optimization

아래 흐름도는 Step 78의 고정 노출 간격 기반
Python 연구 벤치마크를 설명합니다.

```mermaid
flowchart TD

    A([Start]) --> B["Load interference timeline"]

    B --> C["Validate source report"]

    C --> D["Build prefix sums"]

    D --> E["Generate candidate start times"]

    E --> F["Evaluate objective function"]

    F --> G{"Better schedule?"}

    G -->|Yes| H["Update best schedule"]

    G -->|No| I{"More candidates?"}

    H --> I

    I -->|Yes| F

    I -->|No| J["Validate against 1-second reference"]

    J --> K["Compare with baseline"]

    K --> L["Export recommended schedule"]

    L --> Z([End])
```

---

## 8. Large-Scale Visualization Data Flow

```mermaid
sequenceDiagram

    participant Browser
    participant API as Spring Boot
    participant Catalog as Catalog JSON
    participant Positions as Position Binary
    participant Pairs as Pair Binary

    Browser->>API: GET catalog
    API->>Catalog: Read object metadata
    Catalog-->>API: JSON
    API-->>Browser: Catalog

    loop Each requested frame

        Browser->>API: GET position frame
        API->>Positions: Read frame bytes
        Positions-->>API: XYZ coordinates
        API-->>Browser: Binary response

        Browser->>API: GET conjunction frame
        API->>Pairs: Read indexed records
        Pairs-->>API: Proximity pairs
        API-->>Browser: Binary response

        Browser->>Browser: Apply coordinate transformation
        Browser->>Browser: Update PointPrimitiveCollection
        Browser->>Browser: Update PolylineCollection

    end
```

실제 프론트엔드는 좌표 프레임과 근접 접근 프레임을
동시에 요청하고, 두 결과를 검증한 후 화면을 갱신합니다.

### 8.1 Position Binary Format

| Property | Value |
|---|---|
| Byte order | Little-endian |
| Position record | Float64 X, Y, Z |
| Record size | 24 bytes |
| Coordinate frame | TEME |
| Unit | Kilometer |
| Layout | Frame-major |

프레임 내 물체 순서는 catalog.json과 일치합니다.

프레임 위치:

    frameOffset = frameIndex * objectCount * 24

전파 실패 좌표는 NaN으로 기록되며
시각화 대상에서 제외됩니다.

### 8.2 Proximity Binary Format

| Field | Type | Bytes |
|---|---|---:|
| Primary NORAD ID | Int32 | 4 |
| Secondary NORAD ID | Int32 | 4 |
| Distance | Float64 | 8 |

총 레코드 크기는 16바이트입니다.

Step 75에서는 프레임별 결과를 거리순으로 정렬하고,
별도의 index.bin 파일에 시작 위치 및 레코드 수를
기록하여 필요한 프레임에 직접 접근합니다.

---

## 9. Research Dashboard Architecture

```mermaid
flowchart LR

    R70["Propagation Report"]
    R71["Accuracy Reports"]
    R72["Spatial Search Report"]
    R73["Parallel Report"]
    R74["Visualization Report"]
    R75["Proximity Validation"]
    R76["Rendering Report"]
    R77["Astronomy Report"]
    R78["Optimization Report"]

    R70 --> API["Research Report API"]
    R71 --> API
    R72 --> API
    R73 --> API
    R74 --> API
    R75 --> API
    R76 --> API
    R77 --> API
    R78 --> API

    API --> Model["Report Validation"]
    Model --> Link["Dataset and Source Hash Checks"]
    Link --> Dashboard["Research Dashboard"]
```

대시보드는 보고서 10개를 조회하고
동일한 데이터셋의 체크섬 및 관련 보고서의
출처 정보를 비교합니다.

Step 71-B는 독립적인 GPS 정밀 궤도 비교 실험이므로
대규모 Space-Track 데이터셋 체크섬 비교에서 제외합니다.

---

## 10. Architectural Limitations

- 웹 분석 엔진과 대규모 연구 엔진은 실행 경로가 다릅니다.
- 대규모 실험은 오프라인 데이터 준비 과정이 필요합니다.
- 프레임 데이터 스트리밍은 로컬 파일에 의존합니다.
- 시각화에는 근사적인 지구 고정 좌표 변환을 사용합니다.
- 시스템은 연구용 로컬 실행 환경을 중심으로 설계되었습니다.
- 다중 사용자 서비스 운영 및 외부 공개 배포를 위한
  인증, 접근 제어, 자원 제한은 추가 검토가 필요합니다.