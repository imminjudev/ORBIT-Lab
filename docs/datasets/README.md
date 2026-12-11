# ORBIT-Lab Research Datasets

## 1. Purpose

실제 인공위성 궤도 데이터를 기반으로 ORBIT-Lab의
궤도 전파 및 충돌 근접 분석 알고리즘을 평가하기 위한
연구용 데이터셋입니다.

## 2. Data Source

- Provider: CelesTrak
- Group: Earth Resources
- Format: OMM-based CSV
- Propagation Model: SGP4

Source:

https://celestrak.org/NORAD/elements/gp.php?GROUP=resource&FORMAT=csv

Usage Policy:

https://celestrak.org/usage-policy.php

## 3. Dataset Configuration

| Dataset | Satellites | Pairs |
|---|---:|---:|
| satellites_010.csv | 10 | 45 |
| satellites_025.csv | 25 | 300 |
| satellites_050.csv | 50 | 1225 |
| satellites_100.csv | 100 | 4950 |

## 4. Data Validation

- OMM 필수 필드 검증
- NORAD 식별 번호 검증
- 중복 위성 제거
- Epoch 유효성 검증
- 이심률 검증
- 평균 운동 검증
- 궤도 경사각 검증
- 궤도 요소 수치 검증
- SGP4 Ephemeris Type 검증

## 5. Selection Policy

유효한 궤도 요소 중 동일 NORAD ID의 가장 최근
Epoch 데이터를 선택합니다.

NORAD ID 오름차순으로 정렬하여 동일한 원본에서
10개, 25개, 50개, 100개의 중첩 데이터셋을 생성합니다.

## 6. Reproducibility

resource-manifest.json에 다음 정보를 기록합니다.

- 데이터 출처
- 다운로드 시각
- 분석 기준 시각
- 원본 데이터 SHA-256
- 실험 데이터 SHA-256
- 위성 식별 번호
- 데이터셋 규모
- Epoch 범위
- 데이터 선택 및 검증 조건

기존 원본 스냅샷은 자동 갱신하지 않습니다.

## 7. Research Applications

- SGP4 orbital propagation
- Conjunction detection
- Closest approach calculation
- Sequential all-pairs analysis
- Cached all-pairs analysis
- Parallel all-pairs analysis
- Spatial hashing
- Spatial-temporal screening

## 8. Limitations

GP 궤도 요소는 정밀 위치 관측값이 아니며,
실제 위성 위치에 대한 오차가 존재할 수 있습니다.

Earth Resources 그룹은 전체 인공위성을 대표하지 않습니다.

충돌 근접 분석은 거리 기반 접근 탐색이며,
실제 충돌 확률을 계산하는 것은 아닙니다.

## 9. Preparation

Run from the repository root:

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\prepare-satellite-dataset.ps1