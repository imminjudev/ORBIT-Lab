
#include <iostream>
#include <iomanip>
#include <exception>
#include <chrono>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"
#include "observation/PassPredictor.hpp"

using namespace orbit;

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

    printEvent("AOS APPROXIMATION", pass.aos);

    printEvent(
        "MAX ELEVATION SAMPLE",
        pass.maxElevation
    );

    printEvent("LOS APPROXIMATION", pass.los);

    std::cout << "Duration: "
              << pass.getDurationMinutes()
              << " min\n";

    std::cout << std::boolalpha;

    std::cout << "Clipped At Start: "
              << pass.clippedAtStart << "\n";

    std::cout << "Clipped At End: "
              << pass.clippedAtEnd << "\n\n";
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

        // ISS 궤도 데이터 읽기
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;
        propagator.initialize(iss);

        // 관측자 설정
        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        // 탐색 설정
        PassSearchConfig config;

        config.minElevation = 10.0;
        config.stepSeconds = 30.0;
        config.timeTolerance = 0.1;

        PassPredictor predictor(config);

        // 탐색 기간: Epoch부터 24시간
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
                  << " sec\n\n";

        // 성능 측정 시작
        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        // 위성 통과 탐색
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

        // 통과 결과 출력
        for (std::size_t i = 0;
             i < passes.size();
             ++i)
        {
            printPass(
                passes[i],
                i + 1
            );
        }

        // 전체 통과 시간
        double totalDuration = 0.0;

        for (const auto& pass : passes)
        {
            totalDuration +=
                pass.getDurationMinutes();
        }

        // 최종 결과 출력
        std::cout << "====================================\n";
        std::cout << "             SUMMARY                \n";
        std::cout << "====================================\n";

        std::cout << "Total Passes: "
                  << passes.size()
                  << "\n";

        std::cout << "Total Pass Duration: "
                  << totalDuration
                  << " min\n";

        std::cout << "Execution Time: "
                  << elapsed.count()
                  << " ms\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
