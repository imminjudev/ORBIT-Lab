
#include <iostream>
#include <iomanip>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <filesystem>

#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"

using namespace orbit;

// NORAD ID로 위성 검색
const OMM& findSatellite(
    const std::vector<OMM>& satellites,
    int noradId
)
{
    const auto result =
        std::find_if(
            satellites.begin(),
            satellites.end(),

            [noradId](const OMM& satellite)
            {
                return satellite.noradId == noradId;
            }
        );

    if (result == satellites.end())
    {
        throw std::runtime_error(
            "Satellite not found: "
            + std::to_string(noradId)
        );
    }

    return *result;
}

// 명령줄 NORAD ID 검증
int parseNoradId(const std::string& text)
{
    std::size_t consumed = 0;

    const int id =
        std::stoi(text, &consumed);

    if (consumed != text.size() || id <= 0)
    {
        throw std::invalid_argument(
            "Invalid NORAD ID: " + text
        );
    }

    return id;
}

// 명령줄 양수 실수 검증
double parsePositiveDouble(
    const std::string& text
)
{
    std::size_t consumed = 0;

    const double value =
        std::stod(text, &consumed);

    if (consumed != text.size() ||
        !std::isfinite(value) ||
        value <= 0.0)
    {
        throw std::invalid_argument(
            "Invalid numeric argument: " + text
        );
    }

    return value;
}

// 상대 운동 샘플 출력
void printMotion(
    const RelativeMotion& motion
)
{
    std::cout << "UTC: "
              << TimeUtils::toISO8601(
                     motion.timestamp
                 )
              << "\n";

    std::cout << "Distance: "
              << motion.distance
              << " km\n";

    std::cout << "Relative Speed: "
              << motion.relativeSpeed
              << " km/s\n";

    std::cout << "Range Rate: ";

    if (motion.rangeRate.has_value())
    {
        std::cout << *motion.rangeRate
                  << " km/s\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << "Motion State: "
              << RelativeMotionCalculator
                    ::motionStateToString(
                        motion.motionState
                    )
              << "\n";
}

// 지역 최솟값 후보 출력
void printLocalMinimum(
    const ConjunctionScanResult& result,
    const LocalMinimumCandidate& candidate,
    std::size_t index
)
{
    const auto& minimum =
        result.samples.at(
            candidate.minimumIndex
        );

    const auto& left =
        result.samples.at(
            candidate.leftIndex
        );

    const auto& right =
        result.samples.at(
            candidate.rightIndex
        );

    std::cout
        << "------------------------------------\n";

    std::cout
        << "LOCAL MINIMUM #" << index << "\n";

    std::cout
        << "------------------------------------\n";

    printMotion(minimum);

    std::cout << "Bracket Start UTC: "
              << TimeUtils::toISO8601(
                     left.timestamp
                 )
              << "\n";

    std::cout << "Bracket End UTC: "
              << TimeUtils::toISO8601(
                     right.timestamp
                 )
              << "\n";

    std::cout << std::boolalpha;

    std::cout << "Within Threshold: "
              << (
                  minimum.distance <=
                      result.screeningThresholdKm
                 )
              << "\n";

    std::cout << "Plateau: "
              << candidate.isPlateau()
              << "\n";

    std::cout << "Plateau Sample Count: "
              << candidate.plateauEndIndex
                 - candidate.plateauStartIndex + 1
              << "\n";

    std::cout << "Minimum At Boundary: "
              << candidate.minimumAtBoundary
              << "\n\n";
}

// 기준 거리 후보 구간 출력
void printScreeningWindow(
    const ConjunctionScanResult& result,
    const ScreeningWindow& window,
    std::size_t index
)
{
    const auto& first =
        result.samples.at(window.startIndex);

    const auto& last =
        result.samples.at(window.endIndex);

    const auto& minimum =
        result.samples.at(window.minimumIndex);

    const double sampledSpan =
        TimeUtils::minutesBetween(
            first.timestamp,
            last.timestamp
        ) * 60.0;

    std::cout
        << "------------------------------------\n";

    std::cout
        << "SCREENING WINDOW #" << index << "\n";

    std::cout
        << "------------------------------------\n";

    std::cout << "First Sample UTC: "
              << TimeUtils::toISO8601(
                     first.timestamp
                 )
              << "\n";

    std::cout << "Last Sample UTC: "
              << TimeUtils::toISO8601(
                     last.timestamp
                 )
              << "\n";

    std::cout << "Sample Count: "
              << window.endIndex
                 - window.startIndex + 1
              << "\n";

    // 정밀한 근접 접근 지속 시간이 아님
    std::cout << "Sampled Time Span: "
              << sampledSpan
              << " sec\n";

    std::cout << "Minimum Distance: "
              << minimum.distance
              << " km\n";

    std::cout << "Minimum Sample UTC: "
              << TimeUtils::toISO8601(
                     minimum.timestamp
                 )
              << "\n";

    std::cout << std::boolalpha;

    std::cout << "Clipped At Start: "
              << window.clippedAtStart
              << "\n";

    std::cout << "Clipped At End: "
              << window.clippedAtEnd
              << "\n\n";
}

int main(int argc, char* argv[])
{
    std::cout
        << "====================================\n";
    std::cout
        << "          ORBIT Lab v0.2.0          \n";
    std::cout
        << "      Satellite Conjunction Scan   \n";
    std::cout
        << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(8);

        if (argc > 8 || argc == 3)
        {
            throw std::invalid_argument(
                "Usage: conjunction_engine "
                "[omm_csv] "
                "[primary_id secondary_id] "
                "[start_utc] "
                "[duration_hours] "
                "[step_seconds] "
                "[threshold_km]"
            );
        }

        // --------------------------------
        // 1. 입력 설정
        // --------------------------------

        const std::string inputPath =
            argc >= 2
                ? argv[1]
                : "data/raw/stations.csv";

        const int primaryId =
            argc >= 4
                ? parseNoradId(argv[2])
                : 25544;

        const int secondaryId =
            argc >= 4
                ? parseNoradId(argv[3])
                : 48274;

        if (primaryId == secondaryId)
        {
            throw std::invalid_argument(
                "Satellite IDs must differ"
            );
        }

        const double durationHours =
            argc >= 6
                ? parsePositiveDouble(argv[5])
                : 24.0;

        // 초기 프로그램은 최대 7일 탐색 지원
        if (durationHours > 168.0)
        {
            throw std::invalid_argument(
                "Search duration exceeds 168 hours"
            );
        }

        ConjunctionSearchConfig config;

        config.stepSeconds =
            argc >= 7
                ? parsePositiveDouble(argv[6])
                : 30.0;

        config.screeningThresholdKm =
            argc >= 8
                ? parsePositiveDouble(argv[7])
                : 100.0;

        config.timeTolerance = 0.1;

        ConjunctionDetector detector(config);

        // --------------------------------
        // 2. 위성 데이터 읽기
        // --------------------------------

        const auto satellites =
            OMMParser::loadFromFile(inputPath);

        const auto& primary =
            findSatellite(
                satellites,
                primaryId
            );

        const auto& secondary =
            findSatellite(
                satellites,
                secondaryId
            );

        // --------------------------------
        // 3. SGP4 초기화
        // --------------------------------

        SGP4Propagator primaryPropagator;
        SGP4Propagator secondaryPropagator;

        primaryPropagator.initialize(primary);
        secondaryPropagator.initialize(secondary);

        const auto start =
            argc >= 5
                ? TimeUtils::parseISO8601(argv[4])
                : std::max(
                    primaryPropagator.getEpoch(),
                    secondaryPropagator.getEpoch()
                );

        const auto end =
            TimeUtils::addMinutes(
                start,
                durationHours * 60.0
            );

        // --------------------------------
        // 4. 설정 출력
        // --------------------------------

        std::cout << "[CONFIGURATION]\n";

        std::cout << "Input File: "
                  << inputPath << "\n";

        std::cout << "Primary: "
                  << primary.name
                  << " (" << primaryId << ")\n";

        std::cout << "Secondary: "
                  << secondary.name
                  << " (" << secondaryId << ")\n";

        std::cout << "Primary Epoch: "
                  << TimeUtils::toISO8601(
                         primaryPropagator.getEpoch()
                     )
                  << "\n";

        std::cout << "Secondary Epoch: "
                  << TimeUtils::toISO8601(
                         secondaryPropagator.getEpoch()
                     )
                  << "\n";

        std::cout << "Start UTC: "
                  << TimeUtils::toISO8601(start)
                  << "\n";

        std::cout << "End UTC: "
                  << TimeUtils::toISO8601(end)
                  << "\n";

        std::cout << "Duration: "
                  << durationHours
                  << " hours\n";

        std::cout << "Search Step: "
                  << config.stepSeconds
                  << " sec\n";

        std::cout << "Screening Threshold: "
                  << config.screeningThresholdKm
                  << " km\n";

        std::cout << "Coordinate Frame: TEME\n\n";

        // --------------------------------
        // 5. 거리 변화 탐색
        // --------------------------------

        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        const auto result =
            detector.scan(
                primaryPropagator,
                secondaryPropagator,
                start,
                end
            );

        const auto benchmarkEnd =
            std::chrono::steady_clock::now();

        const std::chrono::duration<
            double, std::milli
        > elapsed =
            benchmarkEnd - benchmarkStart;

        // --------------------------------
        // 6. 최소 및 최대 거리 출력
        // --------------------------------

        std::cout << "[GLOBAL MINIMUM SAMPLE]\n";

        printMotion(result.getMinimum());

        std::cout << "\n";

        std::cout << "[GLOBAL MAXIMUM SAMPLE]\n";

        printMotion(result.getMaximum());

        std::cout << "\n";

        // --------------------------------
        // 7. 지역 최솟값 후보 출력
        // --------------------------------

        std::cout
            << "====================================\n";
        std::cout
            << "          LOCAL MINIMA             \n";
        std::cout
            << "====================================\n\n";

        // 콘솔 출력은 최대 20개로 제한
        constexpr std::size_t PRINT_LIMIT = 20;

        const auto minimaToPrint =
            std::min(
                PRINT_LIMIT,
                result.localMinima.size()
            );

        for (std::size_t i = 0;
             i < minimaToPrint;
             ++i)
        {
            printLocalMinimum(
                result,
                result.localMinima[i],
                i + 1
            );
        }

        if (result.localMinima.size() >
            minimaToPrint)
        {
            std::cout
                << "Additional minima not displayed: "
                << result.localMinima.size()
                   - minimaToPrint
                << "\n\n";
        }

        // --------------------------------
        // 8. 기준 거리 후보 구간 출력
        // --------------------------------

        std::cout
            << "====================================\n";
        std::cout
            << "         SCREENING WINDOWS         \n";
        std::cout
            << "====================================\n\n";

        if (result.screeningWindows.empty())
        {
            std::cout
                << "No sampled distances within threshold.\n\n";
        }

        const auto windowsToPrint =
            std::min(
                PRINT_LIMIT,
                result.screeningWindows.size()
            );

        for (std::size_t i = 0;
             i < windowsToPrint;
             ++i)
        {
            printScreeningWindow(
                result,
                result.screeningWindows[i],
                i + 1
            );
        }

        if (result.screeningWindows.size() >
            windowsToPrint)
        {
            std::cout
                << "Additional windows not displayed: "
                << result.screeningWindows.size()
                   - windowsToPrint
                << "\n\n";
        }

        // --------------------------------
        // 9. CSV 파일 저장
        // --------------------------------

        const std::filesystem::path outputPath =
            "data/processed/conjunction_"
            + std::to_string(primaryId)
            + "_"
            + std::to_string(secondaryId)
            + ".csv";

        std::filesystem::create_directories(
            outputPath.parent_path()
        );

        std::ofstream output(
            outputPath,
            std::ios::out | std::ios::trunc
        );

        if (!output.is_open())
        {
            throw std::runtime_error(
                "Cannot open conjunction CSV"
            );
        }

        ConjunctionDetector::writeCSV(
            result,
            output
        );

        output.close();

        if (!output)
        {
            throw std::runtime_error(
                "Failed to close conjunction CSV"
            );
        }

        // --------------------------------
        // 10. 통계 계산
        // --------------------------------

        std::size_t withinThreshold = 0;
        std::size_t approaching = 0;
        std::size_t separating = 0;
        std::size_t stationary = 0;
        std::size_t undefined = 0;

        for (const auto& sample : result.samples)
        {
            if (sample.distance <=
                config.screeningThresholdKm)
            {
                ++withinThreshold;
            }

            switch (sample.motionState)
            {
            case MotionState::Approaching:
                ++approaching;
                break;

            case MotionState::Separating:
                ++separating;
                break;

            case MotionState::StationaryRange:
                ++stationary;
                break;

            case MotionState::Undefined:
                ++undefined;
                break;
            }
        }

        const auto sampleCount =
            result.getSampleCount();

        const double averageTimeMicroseconds =
            elapsed.count() * 1000.0
            / static_cast<double>(sampleCount);

        // --------------------------------
        // 11. 최종 결과
        // --------------------------------

        std::cout
            << "====================================\n";
        std::cout
            << "             SUMMARY               \n";
        std::cout
            << "====================================\n";

        std::cout << "Total Samples: "
                  << sampleCount
                  << "\n";

        std::cout << "SGP4 Evaluations: "
                  << sampleCount * 2
                  << "\n";

        std::cout << "Relative Motion Evaluations: "
                  << sampleCount
                  << "\n";

        std::cout << "Minimum Sample Distance: "
                  << result.getMinimum().distance
                  << " km\n";

        std::cout << "Maximum Sample Distance: "
                  << result.getMaximum().distance
                  << " km\n";

        std::cout << "Local Minimum Candidates: "
                  << result.localMinima.size()
                  << "\n";

        std::cout << "Screening Windows: "
                  << result.screeningWindows.size()
                  << "\n";

        std::cout << "Samples Within Threshold: "
                  << withinThreshold
                  << "\n";

        std::cout << "Approaching Samples: "
                  << approaching
                  << "\n";

        std::cout << "Separating Samples: "
                  << separating
                  << "\n";

        std::cout << "Stationary Range Samples: "
                  << stationary
                  << "\n";

        std::cout << "Undefined Motion Samples: "
                  << undefined
                  << "\n";

        std::cout << "Scan Time: "
                  << elapsed.count()
                  << " ms\n";

        std::cout << "Average Time Per Sample: "
                  << averageTimeMicroseconds
                  << " us\n";

        std::cout << "CSV Export: SUCCESS\n";

        std::cout << "Output File: "
                  << outputPath.string()
                  << "\n";

        // 모든 샘플에서 예측 위치가 거의 같은 경우
        if (result.getMaximum().distance <= 1e-9)
        {
            std::cout
                << "\n[DATA QUALITY NOTICE]\n";

            std::cout
                << "Coincident predicted positions "
                << "throughout sampled interval.\n";

            std::cout
                << "Check orbital data and object association.\n";
        }

        std::cout
            << "\nNOTE: Sample-based conjunction screening.\n";

        std::cout
            << "Continuous TCA refinement is not implemented.\n";

        std::cout
            << "Collision probability is not calculated.\n";

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
