
#pragma once

#include <vector>
#include <cstddef>

#include "conjunction/RelativeMotion.hpp"

namespace orbit
{
    // 근접 접근 탐색 설정
    struct ConjunctionSearchConfig
    {
        // 기본 탐색 간격 (seconds)
        double stepSeconds{30.0};

        // 근접 접근 탐색 기준 거리 (km)
        double screeningThresholdKm{100.0};

        // Step 18 정밀 탐색에서 사용할 허용 오차
        double timeTolerance{0.1};

        // 과도한 메모리 사용 방지
        std::size_t maxSamples{1000000};
    };

    // 지역 최솟값 후보
    struct LocalMinimumCandidate
    {
        // 정밀 탐색 범위의 왼쪽 인덱스
        std::size_t leftIndex{0};

        // 대표 최소 거리 샘플 인덱스
        std::size_t minimumIndex{0};

        // 정밀 탐색 범위의 오른쪽 인덱스
        std::size_t rightIndex{0};

        // 동일 거리값의 연속 구간
        std::size_t plateauStartIndex{0};
        std::size_t plateauEndIndex{0};

        // 탐색 시작 또는 종료 경계에 위치
        bool minimumAtBoundary{false};

        bool isPlateau() const
        {
            return plateauEndIndex >
                   plateauStartIndex;
        }
    };

    // 기준 거리 이하의 연속 샘플 구간
    struct ScreeningWindow
    {
        std::size_t startIndex{0};
        std::size_t endIndex{0};

        std::size_t minimumIndex{0};

        bool clippedAtStart{false};
        bool clippedAtEnd{false};
    };

    // 두 위성의 전체 거리 탐색 결과
    struct ConjunctionScanResult
    {
        int primaryNoradId{0};
        int secondaryNoradId{0};

        TimeUtils::TimePoint searchStart{};
        TimeUtils::TimePoint searchEnd{};

        double screeningThresholdKm{0.0};

        // 전체 상대 운동 샘플
        std::vector<RelativeMotion> samples;

        // 전체 샘플 중 최소 거리 인덱스
        std::size_t minimumIndex{0};

        // 전체 샘플 중 최대 거리 인덱스
        std::size_t maximumIndex{0};

        // 지역 최솟값 후보 목록
        std::vector<LocalMinimumCandidate>
            localMinima;

        // 기준 거리 이하의 후보 구간
        std::vector<ScreeningWindow>
            screeningWindows;

        const RelativeMotion& getMinimum() const
        {
            return samples.at(minimumIndex);
        }

        const RelativeMotion& getMaximum() const
        {
            return samples.at(maximumIndex);
        }

        std::size_t getSampleCount() const
        {
            return samples.size();
        }
    };
}
