# ORBIT-Lab

### Large-Scale Orbital Analysis & Research Platform

대규모 우주 물체의 궤도 전파, 근접 접근 분석,
천문 관측 간섭 예측 및 관측 일정 최적화를 위한
고성능 과학 계산·시각화 연구 플랫폼.

ORBIT-Lab is a scientific computing and visualization
platform for large-scale orbital propagation,
proximity screening, astronomical observation interference
analysis, and observation schedule optimization.

![C++](https://img.shields.io/badge/C++-20-00599C)
![Java](https://img.shields.io/badge/Java-21-2563eb)
![Spring Boot](https://img.shields.io/badge/Spring_Boot-4.1.3-2563eb)
![MySQL](https://img.shields.io/badge/MySQL-8.0-2563eb)
![CesiumJS](https://img.shields.io/badge/CesiumJS-1.124-2563eb)

---

## 1. Project Overview

ORBIT-Lab은 실제 위성 궤도 데이터를 기반으로
대규모 우주 환경을 계산하고 분석하기 위해 개발한
컴퓨터공학 연구 프로젝트입니다.

수만 개의 우주 물체를 대상으로 발생하는
계산 복잡도 및 메모리 사용량 문제를 해결하기 위해
공간 해싱, 캐싱, 병렬처리 및 데이터 스트리밍
기법을 적용했습니다.

### Research Objectives

- 대규모 위성 궤도 계산의 연산 성능 개선
- 공간 분할 기반 근접 접근 탐색
- 멀티스레드 병렬처리 성능 분석
- 대규모 3D 그래픽 렌더링
- 천문 관측 시야 간섭 예측
- 관측 일정 최적화

---

## 2. Research Highlights

| Research Metric | Experimental Result |
|---|---:|
| 분석 우주 물체 | 32,652개 |
| 이론적 전체 물체 쌍 | 533,060,226쌍 |
| 24시간 궤도 전파 시도 | 47,051,532회 |
| 초당 궤도 전파 처리량 | 22,549,268회/s |
| 궤도 전파 병렬처리 속도 향상 | 7.27배 |
| 공간 해싱 속도 향상 | 256.35배 |
| 거리 비교 횟수 감소 | 99.995% |
| 병렬 근접 접근 분석 속도 향상 | 4.59배 |
| 24시간 근접 접근 계산 시간 | 11.945초 |
| 검증된 근접 접근 탐지 샘플 | 7,928,854회 |
| SGP4 구현 간 위치 RMSE | 0.9684mm |
| IGS 정밀 궤도 대비 위치 RMSE | 1.259km |
| 대규모 PointPrimitive 렌더링 | 60.00 FPS |
| 천문 관측 간섭 평가 대상 | 58,806,252개 상태 |
| 관측 간섭 노출 감소율 | 60% (1° 시야) |

위 수치는 각각의 연구 실험 조건에서 측정한 결과입니다.

공간 해싱 성능은 동일한 3개 검증 프레임의
전수 비교 결과와 비교했으며, 렌더링 성능은
960×540 해상도의 통제된 환경에서 측정했습니다.

SGP4 구현 간 수치적 일치도는 실제 위성의
물리적 위치 정확도와 구분됩니다.

근접 접근 탐지 횟수는 실제 충돌 사건 수가 아닙니다.

Detailed results: [Research Documentation](docs/RESEARCH.md)

---

## 3. System Architecture

```mermaid
flowchart TB
    U["User"]

    subgraph Frontend
        V["HTML / CSS"]
        JS["JavaScript MVC"]
        C["CesiumJS"]
        CH["Chart.js"]
    end

    subgraph Backend
        API["Spring Boot REST API"]
        S["Service Layer"]
        R["JPA Repository"]
    end

    subgraph Engine
        P["SGP4 Propagation"]
        H["Spatial Hashing"]
        T["Multithreading"]
        A["Astronomy Analysis"]
        O["Schedule Optimization"]
    end

    DB[("MySQL")]
    DATA[("Local Research Data")]
    REPORT[("Validation Reports")]
    SCRIPT["PowerShell / Python"]

    U --> V
    V --> JS
    JS --> C
    JS --> CH
    JS --> API
    API --> S
    S --> R
    R --> DB
    S --> Engine
    S --> DATA
    S --> REPORT
    SCRIPT --> Engine
    SCRIPT --> REPORT
    Engine --> DATA
```

[Detailed System Architecture](docs/ARCHITECTURE.md)

---

## 4. Core Features

### Orbital Propagation

- TLE 및 OMM 궤도 요소 처리
- SGP4 기반 위치 및 속도 계산
- TEME 좌표계 기반 궤도 전파
- 위성 궤적 시각화

### Conjunction Analysis

- 상대 위치 및 상대 속도 계산
- All-Pairs 근접 접근 탐색
- 최근접 접근 시각 분석
- Spatial Grid 및 Spatial Hash
- 시공간 접근 후보 탐색

### High-Performance Computing

- ThreadPool 기반 병렬처리
- 위성 상태 캐싱
- 제한된 프레임 묶음 처리
- 메모리 사용량 측정
- 스레드별 처리량 및 병렬 효율 평가

### Astronomy Analysis

- 천체 및 관측소 관리
- 천체 관측 가능 여부 분석
- 망원경 관측 시야 분석
- 위성 시야 통과 예측
- 노출 구간 간섭 분석
- 위성 밝기 모델
- 관측 일정 최적화

### Large-Scale Visualization

- 32,652개 우주 물체 시각화
- 24시간 시뮬레이션 재생
- 물체 유형 필터
- 근접 접근 연결선
- 고도별 공간 밀도 분석
- 지구 중심 방향별 분포 히트맵
- 렌더링 성능 벤치마크

### Research Dashboard

- 궤도 전파 성능
- 알고리즘 비교
- 정확도 검증
- 그래픽 성능
- 천문 관측 간섭
- 관측 일정 최적화

---

## 5. Technology Stack

| Layer | Technology |
|---|---|
| Scientific Computing | C++20 |
| Build System | CMake |
| Orbital Model | SGP4 |
| Parallel Processing | C++ Threads / ThreadPool |
| Backend | Java 21 / Spring Boot |
| Database | MySQL 8.0 |
| Persistence | Spring Data JPA |
| Frontend | HTML5 / CSS3 / Vanilla JavaScript |
| 3D Visualization | CesiumJS 1.124 |
| Charts | Chart.js 4.5.1 |
| Research | Python / NumPy / Astropy |
| Automation | PowerShell |
| Version Control | Git / GitHub |

---

## 6. Project Structure

```text
ORBIT-Lab/
├── engine/
│   ├── include/
│   ├── src/
│   ├── external/
│   ├── tests/
│   ├── large-scale/
│   └── CMakeLists.txt
├── backend/
│   ├── src/main/java/
│   ├── src/main/resources/
│   └── pom.xml
├── frontend/
│   ├── index.html
│   ├── pages/
│   ├── css/
│   └── js/
│       ├── api/
│       ├── models/
│       ├── views/
│       └── controllers/
├── scripts/
├── data/
│   ├── raw/
│   └── processed/
└── docs/
    ├── datasets/
    ├── validation/
    ├── ARCHITECTURE.md
    ├── RESEARCH.md
    └── GETTING_STARTED.md
```

빌드 산출물과 대용량 연구 데이터는
Git 저장소에서 제외합니다.

---

## 7. Getting Started

### Requirements

- Windows 10 또는 Windows 11
- Visual Studio C++ Build Tools
- CMake 3.20 이상
- Java Development Kit 21
- MySQL 8.0
- Python 연구 실행 환경
- WebGL 지원 브라우저

### Build C++ Engine

```powershell
cmake -S engine -B engine/build

cmake --build engine/build --config Release --parallel

ctest --test-dir engine/build -C Release --output-on-failure
```

### Build Large-Scale Engine

```powershell
cmake -S engine/large-scale -B engine/build/large-scale

cmake --build engine/build/large-scale --config Release --parallel
```

### Run Backend

MySQL 스키마와 데이터베이스 환경변수를
먼저 설정해야 합니다.

```powershell
cd backend

$env:ORBITLAB_JOBS_ENABLED="true"

.\mvnw.cmd spring-boot:run
```

### Open Web Application

- Main Dashboard: http://127.0.0.1:8080
- Research Dashboard:
  http://127.0.0.1:8080/pages/research-dashboard.html
- Large-Scale Visualization:
  http://127.0.0.1:8080/pages/large-scale-visualization.html
- Rendering Benchmark:
  http://127.0.0.1:8080/pages/rendering-benchmark.html

대규모 시각화에는 별도로 준비한 로컬 데이터가 필요합니다.

[Full Installation and Execution Guide](docs/GETTING_STARTED.md)

---

## 8. Research Data

- CelesTrak GP Data
- Space-Track GP and GP History
- International GNSS Service SP3 Products
- IGS Satellite Metadata
- IERS Earth Orientation Data

데이터의 출처, 분석 기준 시각 및 SHA-256 체크섬은
연구 데이터 매니페스트와 검증 보고서에 기록합니다.

원본 데이터 재배포는 각 제공자의 이용 조건을 따릅니다.

---

## 9. Documentation

| Document | Description |
|---|---|
| [Architecture](docs/ARCHITECTURE.md) | 시스템 구조 및 클래스 다이어그램 |
| [Research](docs/RESEARCH.md) | 연구 방법론 및 실험 결과 |
| [Getting Started](docs/GETTING_STARTED.md) | 설치, 실행 및 재현 가이드 |
| [Datasets](docs/datasets/) | 연구 데이터 정보 |
| [Validation](docs/validation/) | 실험 검증 보고서 |

---

## 10. Limitations

ORBIT-Lab은 연구 및 교육용 시뮬레이션 플랫폼입니다.

- 실시간 정밀 궤도 결정 시스템이 아닙니다.
- 실제 충돌 확률을 계산하지 않습니다.
- 충돌 회피 기동을 지시하지 않습니다.
- 이산적 시간 샘플링으로 인해 접근이 누락될 수 있습니다.
- 전파 실패 물체가 존재합니다.
- 대규모 천문 관측 실험은 기하학적 간섭을 평가합니다.
- 연구 결과는 사용한 데이터와 하드웨어 조건에 의존합니다.

---

## 11. Development Status

- Phase 1–5: Scientific Computing Engine
- Phase 6: Backend Development
- Phase 7: Frontend Development
- Phase 8: System Integration & Documentation

Final system validation and release are pending.

---

## 12. Developer

**Minju Im**

GitHub: https://github.com/imminjudev

Research interests:

- Computer Architecture
- Parallel Computing
- High-Performance Computing
- Scientific Computing
- System Performance Optimization