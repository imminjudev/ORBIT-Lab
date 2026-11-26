
#include <iostream>
#include <iomanip>
#include <exception>
#include <chrono>
#include <cmath>
#include <string>
#include <stdexcept>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"

using namespace orbit;

// 관측 정보 출력
void printEvent(
    const std::string& label,
    const PassEvent& event
)
{
    std::cout << "[" << label << "]\n";

    std::cout << "UTC: "
              << TimeUtils::toISO8601(
                     event.timestamp
                 )
              << "\n";

    std::cout << "Azimuth: ";

    if (event.observation.azimuthDefined)
    {
        std::cout
            << event.observation.azimuth
            << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << "Elevation: "
              << event.observation.elevation
              << " deg\n";

    std::cout << "Range: "
              << event.observation.range
              << " km\n\n";
}

// 위성 통과 결과 검증
bool validatePass(
    const PassPrediction& pass
)
{
    // 시작 및 종료 시각 검증
    if (pass.aos.timestamp >
        pass.los.timestamp)
    {
        return false;
    }

    // 최대 고도각 시각 검증
    if (pass.maxElevation.timestamp <
            pass.aos.timestamp ||
        pass.maxElevation.timestamp >
            pass.los.timestamp)
    {
        return false;
    }

    // 최근접 시점 존재 여부
    if (!pass.closestApproach.has_value())
    {
        return false;
    }

    const auto& closest =
        *pass.closestApproach;

    // 최근접 시각 검증
    if (closest.timestamp <
            pass.aos.timestamp ||
        closest.timestamp >
            pass.los.timestamp)
    {
        return false;
    }

    constexpr double EPSILON = 1e-8;

    // 최대 고도각 검증
    if (pass.maxElevation.observation.elevation
            + EPSILON <
        pass.aos.observation.elevation ||
        pass.maxElevation.observation.elevation
            + EPSILON <
        pass.los.observation.elevation ||
        pass.maxElevation.observation.elevation
            + EPSILON <
        closest.observation.elevation)
    {
        return false;
    }

    // 최소 거리 검증
    if (closest.observation.range >
            pass.aos.observation.range + EPSILON ||
        closest.observation.range >
            pass.los.observation.range + EPSILON ||
        closest.observation.range >
            pass.maxElevation.observation.range
                + EPSILON)
    {
        return false;
    }

    return true;
}

// 위성 통과 정보 출력
void printPass(
    const PassPrediction& pass,
    std::size_t index
)
{
    std::cout << "====================================\n";
    std::cout << "PASS #" << index << "\n";
    std::cout << "====================================\n";

    std::cout << "Satellite: "
              << pass.satelliteName << "\n";

    std::cout << "NORAD ID: "
              << pass.noradId << "\n";

    std::cout << "Observer: "
              << pass.observerName << "\n\n";

    // AOS
    printEvent(
        pass.clippedAtStart
            ? "START CLIPPED"
            : "AOS REFINED",
        pass.aos
    );

    // 최대 고도각
    printEvent(
        "MAXIMUM ELEVATION",
        pass.maxElevation
    );

    // 최근접 거리
    if (pass.closestApproach.has_value())
    {
        printEvent(
            "CLOSEST APPROACH (TCA)",
            *pass.closestApproach
        );
    }

    // LOS
    printEvent(
        pass.clippedAtEnd
            ? "END CLIPPED"
            : "LOS REFINED",
        pass.los
    );

    // 통과 지속 시간
    std::cout << "Duration: "
              << pass.getDurationMinutes()
              << " min\n";

    std::cout << "Duration: "
              << pass.getDurationSeconds()
              << " sec\n";

    std::cout << "Maximum Elevation: "
              << pass.maxElevation
                     .observation.elevation
              << " deg\n";

    if (pass.closestApproach.has_value())
    {
        const auto& closest =
            *pass.closestApproach;

        std::cout << "Minimum Range: "
                  << closest.observation.range
                  << " km\n";

        // 최대 고도각과 최근접 시각의 차이
        const double timeDifference =
            std::abs(
                TimeUtils::minutesBetween(
                    pass.maxElevation.timestamp,
                    closest.timestamp
                )
            ) * 60.0;

        std::cout << "Max Elevation - TCA Difference: "
                  << timeDifference
                  << " sec\n";
    }

    std::cout << std::boolalpha;

    std::cout << "Clipped At Start: "
              << pass.clippedAtStart << "\n";

    std::cout << "Clipped At End: "
              << pass.clippedAtEnd << "\n";

    // 경계 고도각 오차
    if (!pass.clippedAtStart)
    {
        std::cout << "AOS Elevation Error: "
                  << std::abs(
                         pass.aos.observation.elevation
                         - pass.minElevation
                     )
                  << " deg\n";
    }

    if (!pass.clippedAtEnd)
    {
        std::cout << "LOS Elevation Error: "
                  << std::abs(
                         pass.los.observation.elevation
                         - pass.minElevation
                     )
                  << " deg\n";
    }

    // 통과 결과 검증
    std::cout << "Validation: "
              << (validatePass(pass)
                  ? "PASS"
                  : "FAIL")
              << "\n\n";
}

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(6);

        // ISS 데이터 읽기
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        // SGP4 초기화
        SGP4Propagator propagator;
        propagator.initialize(iss);

        // 지상 관측자
        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        // 위성 통과 탐색 설정
        PassSearchConfig config;

        config.minElevation = 10.0;
        config.stepSeconds = 30.0;
        config.timeTolerance = 0.1;

        PassPredictor predictor(config);

        // Epoch부터 24시간 탐색
        const auto start =
            propagator.getEpoch();

        const auto end =
            TimeUtils::addMinutes(
                start,
                1440.0
            );

        std::cout << "[SEARCH CONFIGURATION]\n";

        std::cout << "Satellite: "
                  << iss.name << "\n";

        std::cout << "Observer: "
                  << observer.getName() << "\n";

        std::cout << "Start UTC: "
                  << TimeUtils::toISO8601(start)
                  << "\n";

        std::cout << "End UTC: "
                  << TimeUtils::toISO8601(end)
                  << "\n";

        std::cout << "Minimum Elevation: "
                  << config.minElevation
                  << " deg\n";

        std::cout << "Search Step: "
                  << config.stepSeconds
                  << " sec\n";

        std::cout << "Time Tolerance: "
                  << config.timeTolerance
                  << " sec\n\n";

        // 성능 측정 시작
        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        const auto passes =
            predictor.predictPasses(
                propagator,
                observer,
                iss.noradId,
                iss.name,
                start,
                end
            );

        // 성능 측정 종료
        const auto benchmarkEnd =
            std::chrono::steady_clock::now();

        const std::chrono::duration<
            double, std::milli
        > elapsed =
            benchmarkEnd - benchmarkStart;

        double totalDuration = 0.0;

        std::size_t passed = 0;
        std::size_t failed = 0;

        const PassPrediction* bestPass = nullptr;
        const PassPrediction* nearestPass = nullptr;

        // 통과 결과 출력 및 통계 계산
        for (std::size_t i = 0;
             i < passes.size();
             ++i)
        {
            const auto& pass = passes[i];

            printPass(pass, i + 1);

            totalDuration +=
                pass.getDurationMinutes();

            if (validatePass(pass))
            {
                ++passed;
            }
            else
            {
                ++failed;
            }

            // 가장 높은 고도각의 통과
            if (bestPass == nullptr ||
                pass.maxElevation.observation.elevation >
                bestPass->maxElevation
                    .observation.elevation)
            {
                bestPass = &pass;
            }

            // 가장 가까운 통과
            if (pass.closestApproach.has_value())
            {
                if (nearestPass == nullptr ||
                    pass.closestApproach
                        ->observation.range <
                    nearestPass->closestApproach
                        ->observation.range)
                {
                    nearestPass = &pass;
                }
            }
        }

        // 전체 요약
        std::cout << "====================================\n";
        std::cout << "             SUMMARY                \n";
        std::cout << "====================================\n";

        std::cout << "Total Passes: "
                  << passes.size() << "\n";

        std::cout << "Total Pass Duration: "
                  << totalDuration << " min\n";

        std::cout << "Execution Time: "
                  << elapsed.count() << " ms\n";

        std::cout << "Validated Passes: "
                  << passed << "\n";

        std::cout << "Failed Validations: "
                  << failed << "\n\n";

        // 가장 높은 고도각
        if (bestPass != nullptr)
        {
            printEvent(
                "BEST ELEVATION PASS",
                bestPass->maxElevation
            );
        }

        // 가장 가까운 위성 통과
        if (nearestPass != nullptr)
        {
            printEvent(
                "NEAREST PASS",
                *nearestPass->closestApproach
            );
        }

        return failed == 0 ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }
}
