# ORBIT-Lab Getting Started

## 1. Requirements

ORBIT-Lab은 Windows 기반 개발 환경에서
구현 및 검증되었습니다.

### Development Environment

| Software | Requirement |
|---|---|
| Operating System | Windows 10 / 11 |
| C++ Compiler | MSVC, C++20 support |
| CMake | 3.20 or later |
| Java | JDK 21 |
| Database | MySQL 8.0 |
| Python | Python 3.10 research environment |
| Browser | WebGL support |
| Git | Version control |

CesiumJS 및 Chart.js는 CDN을 사용하므로
관련 외부 리소스에 접근할 수 있어야 합니다.

Node.js, npm 및 React는 필요하지 않습니다.

---

## 2. Clone Repository

```powershell
cd D:\

git clone https://github.com/imminjudev/ORBIT-Lab.git

cd ORBIT-Lab
```

아래 실행 명령은 프로젝트 경로가
D:\ORBIT-Lab인 환경을 기준으로 합니다.

---

## 3. Verify Development Environment

```powershell
git --version

cmake --version

java -version

python --version

mysql --version
```

Visual Studio Installer에서
C++ 데스크톱 개발 워크로드가 설치되어 있어야 합니다.

---

## 4. Build Scientific Computing Engine

```powershell
cd D:\ORBIT-Lab

cmake -S engine -B engine/build

cmake --build engine/build --config Release --parallel 12
```

CPU 환경에 따라 병렬 빌드 작업 수를 조정합니다.

### Run Engine Tests

```powershell
ctest --test-dir engine/build -C Release --output-on-failure
```

### Verify Required Executables

```powershell
Test-Path .\engine\build\Release\astronomy_report_engine.exe

Test-Path .\engine\build\Release\trajectory_engine.exe
```

모두 True가 출력되어야 합니다.

---

## 5. Build Large-Scale Research Engine

```powershell
cd D:\ORBIT-Lab

cmake -S engine/large-scale -B engine/build/large-scale

cmake --build engine/build/large-scale --config Release --parallel 12
```

### Verify Executables

```powershell
Get-ChildItem .\engine\build\large-scale\Release -Filter *.exe
```

Required applications:

- large_scale_engine.exe
- accuracy_engine.exe
- collision_benchmark_engine.exe
- parallel_collision_engine.exe
- astronomy_benchmark_engine.exe

---

## 6. Python Research Environment

```powershell
cd D:\ORBIT-Lab

python -m venv .\engine\build\research-venv
```

```powershell
$python = "D:\ORBIT-Lab\engine\build\research-venv\Scripts\python.exe"

& $python -m pip install --upgrade pip

& $python -m pip install -r .\scripts\requirements-research.txt
```

Verify dependencies:

```powershell
& $python -c "import numpy, sgp4, astropy; print(numpy.__version__, sgp4.__version__, astropy.__version__)"
```

실험 재현을 위해 저장소에 기록된
의존성 버전을 사용합니다.

---

## 7. MySQL Configuration

ORBIT-Lab 백엔드는 MySQL 8.0을 사용합니다.

Default connection:

    Host: 127.0.0.1
    Port: 3306
    Database: orbitlab
    Username: orbitlab_user

백엔드 설정 파일:

    backend/src/main/resources/application.yml

데이터베이스 테이블 검증에는
Hibernate ddl-auto: validate 설정을 사용합니다.

따라서 서버 실행만으로 테이블이
자동 생성되지 않습니다.

기존 데이터베이스 스키마를 준비하거나
검증된 SQL 스키마 파일을 적용해야 합니다.

저장소에 포함된 SQL 파일은 다음 명령으로
확인할 수 있습니다.

```powershell
git ls-files "*.sql"
```

SQL 파일이 존재하지 않는 경우 기존 개발 환경의
검증된 스키마를 확보한 후 초기화해야 합니다.

### Environment Variables

```powershell
$env:DB_USERNAME = "orbitlab_user"

$env:DB_URL = "jdbc:mysql://127.0.0.1:3306/orbitlab?connectionTimeZone=UTC&forceConnectionTimeZoneToSession=true"
```

PowerShell에서 데이터베이스 비밀번호를 설정합니다.

```powershell
$credential = Get-Credential -UserName "orbitlab_user" -Message "MySQL password"

$env:DB_PASSWORD = $credential.GetNetworkCredential().Password
```

실제 비밀번호를 Git 저장소에 기록하지 않습니다.

---

## 8. Start Backend

```powershell
cd D:\ORBIT-Lab\backend

$env:ORBITLAB_JOBS_ENABLED = "true"

.\mvnw.cmd spring-boot:run
```

Default server address:

    http://127.0.0.1:8080

비동기 분석 작업은 ORBITLAB_JOBS_ENABLED가
true로 설정된 경우 활성화됩니다.

### Health Check

새 PowerShell 터미널에서 실행합니다.

```powershell
Invoke-RestMethod "http://127.0.0.1:8080/actuator/health"
```

### System Information

```powershell
Invoke-RestMethod "http://127.0.0.1:8080/api/v1/system/info"
```

---

## 9. Open Frontend

프론트엔드는 Spring Boot가 정적 리소스로 제공합니다.

별도의 Node.js 개발 서버는 필요하지 않습니다.

| Page | URL |
|---|---|
| Dashboard | / |
| Research Dashboard | /pages/research-dashboard.html |
| Satellite Management | /pages/satellites.html |
| Orbital Elements | /pages/orbital-elements.html |
| Astronomical Targets | /pages/astronomical-targets.html |
| Observation Stations | /pages/observation-stations.html |
| Orbit Visualization | /pages/orbit-visualization.html |
| Large-Scale Visualization | /pages/large-scale-visualization.html |
| Rendering Benchmark | /pages/rendering-benchmark.html |
| Astronomy Analysis | /pages/analysis.html |
| Analysis Jobs | /pages/jobs.html |
| Analysis Results | /pages/results.html |

Base URL:

    http://127.0.0.1:8080

프론트엔드 변경 후 서버를 다시 실행하고,
브라우저에서 Ctrl + F5로 새로고침합니다.

---

## 10. Prepare Research Datasets

대규모 원본 데이터와 가공 데이터는
Git 저장소에서 제외합니다.

### 10.1 Space-Track Dataset

데이터 제공자의 이용 조건에 따라
Space-Track 계정에서 GP CSV 데이터를 확보합니다.

Local source path:

    data/raw/spacetrack/gp.csv

기존 실험 결과를 정확하게 재현하려면
동일한 원본 스냅샷을 사용해야 합니다.

Source and metadata:

    docs/datasets/spacetrack-manifest.json

새로운 GP 데이터를 다운로드하면
기존 연구 데이터셋과 물체 수 및 Epoch가
달라질 수 있습니다.

새 데이터에 대한 실험은 기존 결과의
정확한 재현이 아닌 새로운 실험으로 관리합니다.

### 10.2 Dataset Preparation

```powershell
cd D:\ORBIT-Lab

powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\prepare-large-dataset.ps1
```

기존 매니페스트 및 연구 보고서를 보존해야 하는
경우 별도의 작업 환경에서 데이터 준비를 진행합니다.

### 10.3 Processed Dataset

    data/processed/spacetrack/objects_all.csv

연구 스크립트는 매니페스트에 기록한
SHA-256 체크섬과 실제 데이터의 일치 여부를
확인합니다.

---

## 11. Research Experiment Execution

### Step 70: Propagation Performance

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\benchmark-large-scale.ps1
```

이 실험에는 Step 69의 baseline 실행 프로그램과
관련 검증 데이터가 필요합니다.

새로운 Release 빌드만으로 기존 최적화 전후
비교를 그대로 재현할 수는 없습니다.

### Step 71-A: Numerical Agreement

```powershell
& $python .\scripts\validate-orbital-accuracy.py
```

이 실험은 Step 70의 관련 실패 기록과
원본 데이터셋에 의존합니다.

### Step 71-B: Precise Orbit Comparison

```powershell
& $python .\scripts\validate-precise-orbit.py
```

Required raw files:

    data/raw/precise-orbit/
    ├── IGS0OPSFIN_20250010000_01D_15M_ORB.SP3.gz
    ├── gp-history.csv
    └── igs_satellite_metadata.snx

정밀 궤도 제품과 GP 이력 데이터는
각 데이터 제공자로부터 확보합니다.

IERS 자료의 버전 및 체크섬은
연구 보고서에 기록합니다.

### Step 72: Collision Algorithm Benchmark

```powershell
& $python .\scripts\benchmark-large-scale-collision.py --smoke

& $python .\scripts\benchmark-large-scale-collision.py
```

### Step 73: Parallel Collision Benchmark

```powershell
& $python .\scripts\benchmark-parallel-collision.py --smoke

& $python .\scripts\benchmark-parallel-collision.py
```

Step 72의 상세 실험 출력 파일이 필요합니다.

### Step 74: Visualization Dataset

```powershell
& $python .\scripts\prepare-visualization.py
```

Output:

    data/processed/visualization/step74/

전체 위치 바이너리를 생성하므로
충분한 디스크 공간이 필요합니다.

### Step 75: Conjunction Dataset

```powershell
& $python .\scripts\prepare-conjunction-visualization.py
```

Output:

    data/processed/visualization/step75/

Step 73의 근접 접근 바이너리와
Step 74의 좌표 바이너리가 필요합니다.

기존 출력 디렉터리가 존재하는 경우
자동으로 덮어쓰지 않습니다.

### Step 76: Rendering Performance

다음 페이지를 엽니다.

    http://127.0.0.1:8080/pages/rendering-benchmark.html

전체 실험을 실행한 후 브라우저 측정 보고서를
저장합니다.

```powershell
& $python .\scripts\validate-rendering-benchmark.py "$HOME\Downloads\orbitlab-step76-browser.json"
```

### Step 77: Astronomy Interference

```powershell
& $python .\scripts\benchmark-astronomy-interference.py --smoke

& $python .\scripts\benchmark-astronomy-interference.py
```

### Step 78: Schedule Optimization

```powershell
& $python .\scripts\benchmark-observation-optimization.py
```

Step 77 연구 보고서 및 시계열 CSV를 사용합니다.

---

## 12. Research Dashboard

다음 페이지에서 저장된 연구 결과를 확인합니다.

    http://127.0.0.1:8080/pages/research-dashboard.html

연구 성과 대시보드는 기존 검증 보고서를 읽으므로
모든 대규모 실험을 다시 실행할 필요는 없습니다.

Required reports:

    docs/validation/
    ├── large-scale-step70.json
    ├── large-scale-step71.json
    ├── large-scale-step71b.json
    ├── large-scale-step72.json
    ├── large-scale-step73.json
    ├── large-scale-step74.json
    ├── large-scale-step75.json
    ├── large-scale-step76.json
    ├── large-scale-step77.json
    └── large-scale-step78.json

API check:

```powershell
Invoke-RestMethod "http://127.0.0.1:8080/api/v1/research/reports/78"
```

---

## 13. Troubleshooting

### C++ Executable Not Found

Release 빌드가 완료되었는지 확인합니다.

```powershell
Get-ChildItem .\engine\build -Recurse -Filter *.exe
```

### Database Connection Failure

- MySQL 서비스 실행 여부
- DB_USERNAME 환경변수
- DB_PASSWORD 환경변수
- 데이터베이스 스키마
- 포트 3306 사용 여부

### Engine Job Not Running

```powershell
$env:ORBITLAB_JOBS_ENABLED
```

true로 설정되어 있어야 합니다.

### Visualization Dataset Not Prepared

Step 74 및 Step 75의 출력 파일과
dataset.properties 파일을 확인합니다.

### Research Report Not Found

docs/validation 디렉터리의
보고서 파일을 확인합니다.

### Dataset Checksum Mismatch

기존 연구에서 사용한 원본 데이터 및
가공 데이터와 체크섬이 일치하는지 확인합니다.

검증 조건을 제거하여 강제로
실험을 통과시키지 않습니다.

### JavaScript Loading Failure

- 브라우저 개발자 도구 Console 확인
- CesiumJS 및 Chart.js CDN 접근 확인
- Ctrl + F5 새로고침
- Spring Boot 재실행

---

## 14. Data Management

다음 데이터는 Git에 업로드하지 않습니다.

- C++ build artifacts
- Python virtual environment
- Backend target directory
- Raw Space-Track datasets
- Processed orbital position binaries
- Processed proximity binaries
- Environment secrets

다음 연구 산출물은 Git으로 관리합니다.

- Source code
- Benchmark scripts
- Dataset manifests
- Validation JSON
- Selected experimental CSV
- Architecture documentation
- Research documentation

---

## 15. Reproducibility Notice

저장소에는 연구 코드와 검증 보고서를 포함하지만
대용량 원본 데이터 및 모든 과거 빌드 산출물을
포함하지는 않습니다.

기존 수치를 정확하게 재현하려면 다음 조건이
일치해야 합니다.

- Original dataset snapshot
- Source code revision
- Dependency versions
- Compiler and build configuration
- Experimental settings
- Required intermediate outputs
- Hardware and runtime environment

동일한 알고리즘 결과와 동일한 실행 시간은
서로 다른 검증 대상입니다.

실행 시간은 시스템 부하 및 하드웨어에 따라
달라질 수 있습니다.