# ORBIT-Lab Research Documentation

## 1. Abstract

본 프로젝트는 대규모 우주 물체의 궤도 전파와
근접 접근 분석에서 발생하는 계산 비용을 줄이고,
분석 결과를 천문 관측 일정 최적화에 활용하기 위한
연구 플랫폼을 구현합니다.

32,652개의 실제 우주 물체 데이터를 기반으로
SGP4 궤도 전파, 공간 해싱, 병렬처리,
대규모 그래픽 렌더링 및 천문 관측 간섭 분석의
성능을 정량적으로 평가했습니다.

공간 해싱은 동일한 검증 프레임의 전수 비교 대비
256.35배의 속도 향상을 보였으며,
거리 비교 횟수를 약 99.995% 감소시켰습니다.

병렬 근접 접근 분석은 12스레드 환경에서
1스레드 대비 약 4.59배의 속도 향상을 보였습니다.

관측 일정 최적화 실험에서는 1도 관측 시야의
간섭 탐지 노출 구간 수를 10개에서 4개로
감소시켰습니다.

---

## 2. Research Questions

### RQ1. Orbital Propagation

수만 개의 우주 물체에 대한 궤도 전파를
효율적으로 병렬처리할 수 있는가?

### RQ2. Spatial Search

공간 분할을 이용하여 전체 물체 쌍의
거리 비교 비용을 줄일 수 있는가?

### RQ3. Numerical Accuracy

ORBIT-Lab의 SGP4 결과는 외부 SGP4 구현 및
정밀 궤도 제품과 어느 정도 차이를 보이는가?

### RQ4. Rendering Performance

수만 개의 우주 물체를 시각화할 때
Entity와 PointPrimitive의 성능 차이는 어떠한가?

### RQ5. Astronomy Interference

관측 시야 및 위성 규모에 따라
기하학적 관측 간섭은 어떻게 달라지는가?

### RQ6. Schedule Optimization

관측 시작 시간의 최적화를 통해
간섭이 탐지되는 노출 구간을 감소시킬 수 있는가?

---

## 3. Experimental Environment

### Hardware

| Component | Specification |
|---|---|
| CPU | AMD Ryzen 5 5600 |
| Physical Cores | 6 |
| Logical Threads | 12 |
| GPU | NVIDIA GeForce RTX 3050 |
| Operating System | Windows |

GPU 정보는 Step 76의 브라우저 실험 보고서를
기준으로 합니다.

### Software

- C++20
- MSVC
- CMake
- Java 21
- Spring Boot 4.1.3
- MySQL 8.0
- Python
- NumPy
- python-sgp4
- Astropy
- CesiumJS 1.124
- Chart.js 4.5.1

C++ 성능 실험에는 Release 빌드를 사용했습니다.

---

## 4. Dataset

### 4.1 Large-Scale Dataset

Space-Track GP 데이터를 이용하여
대규모 연구 데이터셋을 구성했습니다.

| Object Type | Count |
|---|---:|
| PAYLOAD | 19,807 |
| DEBRIS | 10,116 |
| ROCKET BODY | 2,224 |
| UNKNOWN | 505 |
| Total | 32,652 |

### 4.2 Dataset Scaling

| Objects | Theoretical Pairs |
|---:|---:|
| 100 | 4,950 |
| 1,000 | 499,500 |
| 5,000 | 12,497,500 |
| 10,000 | 49,995,000 |
| 20,000 | 199,990,000 |
| 30,000 | 449,985,000 |
| 32,652 | 533,060,226 |

전체 물체 쌍 수:

    P(N) = N × (N - 1) / 2

데이터셋은 NORAD ID 오름차순으로 구성한
중첩 부분집합입니다.

따라서 각 부분집합은 전체 우주 물체의
통계적 대표 표본으로 간주하지 않습니다.

Source:

[Space-Track Dataset Manifest](datasets/spacetrack-manifest.json)

### 4.3 Reference Epoch

대규모 분석 기준 시각:

    2026-12-11T04:41:29Z

위 시각은 데이터 준비 과정에서 사용한
분석 기준 시각이며, 실제 다운로드 시각이나
모든 물체의 공통 궤도 요소 Epoch를 뜻하지 않습니다.

---

## 5. Orbital Propagation Performance

### 5.1 Methodology

32,652개 우주 물체의 24시간 궤도를
60초 간격으로 전파합니다.

- Simulation duration: 86,400 seconds
- Sampling interval: 60 seconds
- Frames: 1,441
- Worker threads: 1, 2, 4, 6, 8, 12
- Repetitions: 3

### 5.2 Results

| Threads | Propagation Time (ms) | Speedup |
|---:|---:|---:|
| 1 | 15,158.082 | 1.000 |
| 2 | 8,361.545 | 1.813 |
| 4 | 4,522.848 | 3.351 |
| 6 | 3,149.004 | 4.814 |
| 8 | 2,594.765 | 5.842 |
| 12 | 2,086.222 | 7.266 |

측정값은 반복 실험의 중앙값입니다.

### 5.3 Optimization Result

| Metric | Result |
|---|---:|
| Baseline propagation time | 2,407.551 ms |
| Optimized propagation time | 2,086.222 ms |
| Time reduction | 13.35% |
| Total elapsed time | 2,454.257 ms |
| States per second | 22,549,268 |
| Peak Working Set | 45.92 MiB |
| Parallel efficiency | 60.55% |

Baseline과 Optimized 비교는 모두
12스레드 조건입니다.

병렬화 속도 향상과 최적화에 따른
실행 시간 감소는 별개의 지표입니다.

### 5.4 Propagation Coverage

| Metric | Count |
|---|---:|
| Attempted states | 47,051,532 |
| Successful states | 47,042,772 |
| Failed states | 8,760 |
| Affected objects | 7 |

전파 실패 상태는 정상적인 위치 데이터로
대체하지 않았습니다.

### 5.5 Interpretation

스레드 수가 증가함에 따라 실행 시간이 감소했지만
이론적인 선형 성능 향상에는 도달하지 못했습니다.

스레드 관리 비용, 메모리 접근 및 작업 분배 비용은
병렬 효율에 영향을 줄 수 있는 요인입니다.

본 실험에서는 개별 요인의 기여도를
하드웨어 성능 카운터로 분리 측정하지 않았습니다.

Source:

[Step 70 Report](validation/large-scale-step70.json)

---

## 6. Orbital Accuracy Evaluation

### 6.1 SGP4 Implementation Agreement

ORBIT-Lab의 C++ SGP4 전파 결과를
python-sgp4 라이브러리와 비교했습니다.

| Metric | Result |
|---|---:|
| Full dataset attempts | 816,300 |
| Full dataset jointly successful samples | 816,148 |
| Detailed failure investigation attempts | 10,087 |
| Total comparison attempts | 826,387 |
| Position RMSE, full dataset | 0.968398 mm |
| Position maximum difference, full dataset | 3.696321 mm |
| Velocity RMSE, full dataset | 0.00000101685 m/s |
| Status agreement | 100% |
| Samples outside tolerance | 0 |

두 구현은 동일한 SGP4 모델 계열을 사용하므로
이 결과는 모델 구현의 수치적 일치도를 평가합니다.

실제 위성의 물리적 위치가 밀리미터 단위로
정확하다는 의미는 아닙니다.

Source:

[Step 71-A Report](validation/large-scale-step71.json)

### 6.2 Precise Orbit Comparison

독립적인 GPS 위성 3개의 GP 예측 결과를
IGS 정밀 궤도 제품과 비교했습니다.

- Reference date: 2025-01-01 GPS time
- Reference coordinate frame: IGS20
- Reference time system: GPS
- Sampling interval: 900 seconds
- Objects: 3
- Samples: 288

GPS 시간과 UTC를 구분하고,
역사적 IERS 지구 방향 자료를 이용하여
TEME 좌표를 ITRS로 변환했습니다.

ITRS와 IGS20을 공학적 근사 수준에서 비교합니다.

| Metric | Error |
|---|---:|
| Mean position error | 1,095.785 m |
| Position RMSE | 1,258.660 m |
| Median error | 1,086.782 m |
| P95 error | 2,197.342 m |
| Maximum error | 2,327.667 m |

이 결과는 선택한 GPS 위성, GP Epoch 및
실험 기간에 한정된 예측 오차입니다.

정밀 궤도 제품 역시 불확실성을 가지며,
전체 32,652개 물체에 대한 정확도 검증은 아닙니다.

Source:

[Step 71-B Report](validation/large-scale-step71b.json)

---

## 7. Spatial Search Performance

### 7.1 Computational Complexity

전수 비교 방식의 물체 쌍 탐색은 O(N²)의
비교 비용을 가집니다.

공간 해싱은 물체가 위치한 3차원 공간 셀을
기준으로 접근 후보를 제한합니다.

탐색 비용은 물체 수뿐만 아니라 셀 크기,
물체 분포 및 후보 쌍 밀도에도 의존합니다.

따라서 공간 해싱의 최악 시간 복잡도가
항상 O(N)이라고 가정하지 않습니다.

### 7.2 Experiment

- Objects: 32,652
- Search radius: 100 km
- Simulation frames: 25
- Brute-force audit frames: 3

### 7.3 Results

| Algorithm | Audit Time |
|---|---:|
| All-Pairs | 22,134.237 ms |
| Spatial Grid | 305.382 ms |
| Spatial Hash | 86.344 ms |

| Metric | Result |
|---|---:|
| Spatial Hash speedup | 256.35x |
| Possible comparisons across 25 frames | 13,321,543,085 |
| Actual hash distance comparisons | 666,408 |
| Comparison reduction | 99.995% |
| Unique detected pairs | 121,541 |
| Audit result agreement | 100% |

256.35배의 성능 향상은 동일한 3개 검증 프레임의
실행 시간을 비교한 결과입니다.

25개 전체 프레임의 가능한 비교 횟수는
실제로 수행한 전수 비교 횟수와 구분됩니다.

Source:

[Step 72 Report](validation/large-scale-step72.json)

---

## 8. Parallel Proximity Screening

### 8.1 Methodology

각 시간 프레임의 궤도 전파 및 공간 해싱 작업을
ThreadPool의 Worker에 분배합니다.

- Objects: 32,652
- Duration: 24 hours
- Step: 60 seconds
- Frames: 1,441
- Batch size: 12
- Repetitions: 3

### 8.2 Results

| Metric | Result |
|---|---:|
| Single-worker compute time | 54.811 s |
| Twelve-worker compute time | 11.945 s |
| Twelve-worker total elapsed time | 12.402 s |
| Speedup | 4.588x |
| Parallel efficiency | 38.24% |
| Twelve-worker maximum peak Working Set | 113.59 MiB |
| Detected pair occurrences | 7,928,854 |
| Distance comparison reduction | 99.995% |

동일한 계산 조건에서 생성된 순차 및 병렬
바이너리 결과의 SHA-256 일치를 확인했습니다.

### 8.3 Temporal Screening

1초 간격 참조 샘플과 60초 간격의
확장 반경 후보 탐색을 비교하는 실험을 수행했습니다.

확장 반경:

    expandedRadius = radius + maximumSpeed × timeStep + margin

이 접근은 물체별 최대 속도 가정에 의존합니다.

이산 샘플에 대한 검증이 연속 시간 전체의
접근 누락 방지를 증명하는 것은 아닙니다.

Source:

[Step 73 Report](validation/large-scale-step73.json)

---

## 9. Large-Scale Visualization

### 9.1 Rendering Dataset

| Metric | Value |
|---|---:|
| Objects | 32,652 |
| Frames | 1,441 |
| Position record bytes | 24 |
| Position frame bytes | 783,648 |
| Total position bytes | 1,129,236,768 |

전체 위치 파일을 브라우저에 전송하지 않고
요청된 프레임만 전달합니다.

### 9.2 Proximity Visualization

7,928,854개의 근접 접근 레코드를
위치 바이너리와 연결하고 거리 계산의 일치도를
검증했습니다.

3D 화면에는 가까운 순서대로 최대 200개의
연결선을 표시합니다.

전체 집계는 화면에 표시하는 연결선 수로
제한하지 않습니다.

### 9.3 Spatial Density

고도 구간별 물체 수와 구형 셸 체적을 이용하여
평균 공간 밀도를 계산합니다.

    V = (4 / 3) × pi × (r2³ - r1³)

    density = objectCount / V

지구 중심 방향별 히트맵은 위도 및 경도 구간의
물체 수를 집계하며 면적 보정 밀도가 아닙니다.

Sources:

- [Step 74 Report](validation/large-scale-step74.json)
- [Step 75 Report](validation/large-scale-step75.json)

---

## 10. Rendering Performance Evaluation

### 10.1 Methodology

CesiumJS Entity와 PointPrimitive의 성능을
동일한 데이터와 화면 조건에서 비교했습니다.

- Resolution: 960 × 540
- Warmup: 2 seconds
- Measurement: 5 seconds
- Target position update frequency: 2 Hz
- Repetitions: 3
- Total experiments: 39

외부 지구 이미지 및 부가 분석 UI는
비교 조건에서 제외했습니다.

### 10.2 Results

32,652개 물체 조건:

| Rendering Method | FPS |
|---|---:|
| Entity | 36.3368 |
| PointPrimitive | 60.0044 |
| PointPrimitive + 200 lines | 59.9952 |

| Metric | Result |
|---|---:|
| FPS ratio | 1.6513x |
| CPU submission time ratio | 31.9746x |
| FPS reduction with proximity lines | 0.0153% |

FPS는 각 반복 실험의 평균 FPS에 대한 중앙값입니다.

CPU 호출 시간 비율은 순수 GPU 처리량의
향상 비율을 의미하지 않습니다.

브라우저의 렌더링 루프 및 화면 주사율은
측정 가능한 FPS에 영향을 줍니다.

연결선 추가에 따른 작은 FPS 차이는
측정 변동의 영향을 받을 수 있습니다.

Source:

[Step 76 Report](validation/large-scale-step76.json)

---

## 11. Astronomy Interference Evaluation

### 11.1 Observation Configuration

| Property | Value |
|---|---|
| Observatory | Kitt Peak National Observatory |
| Target | M42 Orion Nebula |
| Latitude | 31.96477778 deg |
| Longitude | -111.5995 deg |
| Altitude | 2.062 km |
| Right ascension | 83.82 deg |
| Declination | -5.3875 deg |
| Duration | 30 minutes |
| Sampling interval | 1 second |
| Exposure duration | 30 seconds |
| Exposure count | 60 |

관측 시야는 특정 망원경의 실제 사양이 아닌
연구용 원형 시야 설정입니다.

### 11.2 Results

| FOV Diameter | Unique Objects | Affected Exposures |
|---:|---:|---:|
| 0.5 deg | 7 | 7 / 60 |
| 1 deg | 26 | 47 / 60 |
| 2 deg | 44 | 60 / 60 |
| 5 deg | 101 | 60 / 60 |

### 11.3 Computational Performance

| Metric | Result |
|---|---:|
| Attempted states | 58,806,252 |
| Successful states | 58,795,446 |
| Failed states | 10,806 |
| Compute time | 6.329 s |
| Total elapsed time | 6.852 s |

### 11.4 Sampling Interval Evaluation

1초 간격 실험을 기준으로 계산한
간섭 탐지 노출 구간 재현율입니다.

| FOV | 5-second Recall | 10-second Recall |
|---:|---:|---:|
| 0.5 deg | 85.71% | 57.14% |
| 1 deg | 95.74% | 93.62% |
| 2 deg | 98.33% | 98.33% |
| 5 deg | 100.00% | 100.00% |

좁은 관측 시야에서 샘플링 간격 증가에 따른
간섭 탐지 누락이 관찰되었습니다.

1초 간격 결과 자체에도 연속 시간의
간섭 누락 가능성이 존재합니다.

Source:

[Step 77 Report](validation/large-scale-step77.json)

---

## 12. Observation Schedule Optimization

### 12.1 Optimization Configuration

- Observation window: 1,800 seconds
- Exposure duration: 30 seconds
- Exposure count: 10
- Gap between exposures: 10 seconds
- Session duration: 390 seconds
- Candidate interval: 10 seconds
- Candidate count: 142
- Timing repetitions: 31

### 12.2 Objective Function

다음 값을 사전식 순서로 최소화합니다.

1. Affected exposure count
2. Affected sample count
3. FOV hit occurrences
4. Observation start delay

### 12.3 Algorithm Comparison

| FOV | Baseline | Exhaustive | Greedy |
|---:|---:|---:|---:|
| 0.5 deg | 2 | 0 | 2 |
| 1 deg | 10 | 4 | 10 |
| 2 deg | 10 | 10 | 10 |
| 5 deg | 10 | 10 | 10 |

모든 결과는 1초 참조 샘플을 기준으로 비교합니다.

### 12.4 Search Performance

| FOV | Exhaustive (ms) | Greedy (ms) |
|---:|---:|---:|
| 0.5 deg | 0.4443 | 0.0082 |
| 1 deg | 0.4375 | 0.0082 |
| 2 deg | 0.4472 | 0.0128 |
| 5 deg | 0.4369 | 0.0088 |

탐색 실행 시간에는 궤도 전파 및
누적합 전처리 시간이 포함되지 않습니다.

Greedy Local Search는 더 적은 후보를 탐색했으나
1초 간격의 네 가지 시야 조건 모두에서
전수 탐색의 전체 목적함수 최적값과 일치하지 않았습니다.

### 12.5 Recommended Observation

1도 관측 시야의 전수 탐색 결과:

| Metric | Value |
|---|---|
| Baseline start | 2026-12-11T04:41:29Z |
| Recommended start | 2026-12-11T04:58:59Z |
| Start delay | 1,050 seconds |
| Baseline affected exposures | 10 |
| Optimized affected exposures | 4 |
| Reduction | 60% |

0.5도 시야에서는 간섭이 탐지된 노출 구간 수가
2개에서 0개로 감소했습니다.

단, 전파 실패 물체가 포함되어 있기 때문에
간섭 미탐지 구간이 실제로 안전한 촬영 구간임을
보장하지 않습니다.

Step 78은 고정된 노출 시간과 간격에서
시작 시간만 조정하는 Python 기반 연구 실험입니다.

기존 C++ 관측 일정 최적화 엔진 전체를 대상으로
성능을 평가한 실험은 아닙니다.

Source:

[Step 78 Report](validation/large-scale-step78.json)

---

## 13. Evaluation Metrics

### Speedup

    S = T_baseline / T_optimized

### Parallel Efficiency

    E = S / workerCount × 100

### Comparison Reduction

    R = (1 - actualChecks / possibleChecks) × 100

### Root Mean Square Error

    RMSE = sqrt(sum(error²) / sampleCount)

### Frames Per Second

    FPS = renderedFrames / elapsedSeconds

### Exposure Interference Reduction

    Reduction = (baseline - optimized) / baseline × 100

Baseline 값이 0인 경우 감소율은 정의하지 않습니다.

### Recall

    Recall = detectedReferenceItems / referenceItems × 100

기준 탐지 항목이 없는 경우 재현율은 정의하지 않습니다.

---

## 14. Research Limitations

### Orbital Accuracy

SGP4는 GP 궤도 요소에 기반한 전파 모델이며
정밀 위치 결정 시스템이 아닙니다.

### Dataset Representation

NORAD ID 기준의 부분집합은 통계적 대표 표본이 아닙니다.

### Temporal Sampling

이산적인 시간 샘플 사이의 접근과 간섭이
누락될 수 있습니다.

### Collision Probability

거리 기반 근접 접근 후보를 평가하며
공분산 기반 실제 충돌 확률은 평가하지 않습니다.

### Photometric Evaluation

대규모 천문 관측 실험에는 위성 밝기,
지구 그림자 및 실제 이미지 손상 모델을
포함하지 않았습니다.

기존 C++ 엔진에 밝기 분석 모듈이 존재하더라도
해당 모듈의 대규모 실험 성능이 검증되었다는
의미는 아닙니다.

### Hardware Dependency

실험 결과는 특정 CPU, GPU, 데이터 및
실행 환경에 의존합니다.

### Observation Scope

천문 관측 간섭 및 일정 최적화 실험은
한 개 관측소와 한 개 천체의 30분 구간에 한정됩니다.

---

## 15. Future Research

- 적응형 시간 샘플링
- 연속 시간 근접 접근 후보 탐색
- GPU 기반 병렬 궤도 전파
- SIMD 기반 연산 최적화
- 캐시 및 메모리 접근 패턴 분석
- 궤도 불확실성 전파
- 충돌 확률 모델
- 위성 밝기 및 관측 장비 모델 정밀화
- 다중 천체 및 다중 관측소 일정 최적화
- 더 다양한 데이터셋 및 하드웨어 검증

---

## 16. Data Sources and References

### Orbital Data

- Space-Track: https://www.space-track.org/
- CelesTrak: https://celestrak.org/
- IGS: https://igs.org/
- NASA CDDIS: https://cddis.nasa.gov/

### Propagation and Scientific Computing

- Vallado et al., Revisiting Spacetrack Report #3
- python-sgp4: https://pypi.org/project/sgp4/
- Astropy: https://www.astropy.org/
- NumPy: https://numpy.org/

### Astronomy

- SIMBAD: https://simbad.cds.unistra.fr/
- NASA Planetary Data System: https://pds.nasa.gov/
- IERS: https://www.iers.org/

### Visualization

- CesiumJS: https://cesium.com/platform/cesiumjs/
- Chart.js: https://www.chartjs.org/

---

## 17. Conclusion

ORBIT-Lab은 대규모 우주 물체를 대상으로 하는
과학 계산 문제에 공간 분할, 병렬처리 및
메모리 관리 기법을 적용한 연구 프로젝트입니다.

실제 궤도 데이터를 이용하여 알고리즘 성능,
수치적 일치도 및 시각화 성능을 평가했으며,
천문 관측 시작 시간 최적화의 활용 가능성을
실험적으로 확인했습니다.

핵심 연구 기여는 새로운 SGP4 모델의 개발이 아니라
기존 궤도 전파 모델을 대규모 데이터 처리,
공간 탐색, 병렬처리 및 천문 관측 분석과 통합하고
그 성능을 정량적으로 평가한 것입니다.