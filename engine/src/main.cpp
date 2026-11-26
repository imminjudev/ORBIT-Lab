
#include <iostream>
#include <iomanip>
#include <exception>
#include <chrono>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
#include <stdexcept>

#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"

#include "propagation/SGP4Propagator.hpp"

#include "observation/Observer.hpp"
#include "observation/ObservationPlanner.hpp"

#include "astronomy/EclipseCalculator.hpp"
#include "astronomy/SolarPositionCalculator.hpp"

using namespace orbit;

// 관측 계획 항목 출력
void printEntry(
    const ObservationPlanEntry& entry
)
{
    const auto& window = entry.window;

    const auto& best =
        window.bestObservation;

    const auto& score =
        entry.score;

    std::cout
        << "====================================\n";

    std::cout
        << "OBSERVATION RANK #"
        << entry.rank << "\n";

    std::cout
        << "====================================\n";

    std::cout << "Satellite: "
              << window.satelliteName
              << "\n";

    std::cout << "NORAD ID: "
              << window.noradId
              << "\n";

    std::cout << "Observer: "
              << window.observerName
              << "\n\n";

    std::cout << "Start UTC: "
              << TimeUtils::toISO8601(
                     window.start.timestamp
                 )
              << "\n";

    std::cout << "End UTC: "
              << TimeUtils::toISO8601(
                     window.end.timestamp
                 )
              << "\n";

    std::cout << "Best UTC: "
              << TimeUtils::toISO8601(
                     best.timestamp
                 )
              << "\n";

    // KST 시각 출력
    const auto kst =
        TimeUtils::addMinutes(
            best.timestamp,
            540.0
        );

    std::string kstText =
        TimeUtils::toISO8601(kst);

    // UTC를 의미하는 Z 제거
    if (!kstText.empty() &&
        kstText.back() == 'Z')
    {
        kstText.pop_back();
    }

    std::cout << "Best KST: "
              << kstText
              << "+09:00\n";

    std::cout << "Duration: "
              << window.getDurationMinutes()
              << " min\n";

    std::cout << "Azimuth: ";

    if (best.satelliteObservation.azimuthDefined)
    {
        std::cout
            << best.satelliteObservation.azimuth
            << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << "Elevation: "
              << best.satelliteObservation.elevation
              << " deg\n";

    std::cout << "Range: "
              << best.satelliteObservation.range
              << " km\n";

    std::cout << "Solar Elevation: "
              << best.solarObservation.elevation
              << " deg\n";

    std::cout << "Twilight: "
              << SolarPositionCalculator
                    ::twilightToString(
                        best.solarObservation.twilight
                    )
              << "\n";

    std::cout << "Eclipse: "
              << EclipseCalculator::typeToString(
                     best.eclipseState.type
                 )
              << "\n";

    std::cout << "Illumination: "
              << best.eclipseState
                     .illuminationFraction * 100.0
              << " %\n\n";

    // 상세 점수 출력
    std::cout << "[SCORE BREAKDOWN]\n";

    std::cout << "Elevation: "
              << score.elevationScore
              << " / 35\n";

    std::cout << "Duration: "
              << score.durationScore
              << " / 25\n";

    std::cout << "Illumination: "
              << score.illuminationScore
              << " / 20\n";

    std::cout << "Darkness: "
              << score.darknessScore
              << " / 10\n";

    std::cout << "Range: "
              << score.rangeScore
              << " / 10\n";

    std::cout << "TOTAL SCORE: "
              << score.getTotalScore()
              << " / 100\n\n";
}

int main(int argc, char* argv[])
{
    std::cout
        << "====================================\n";

    std::cout
        << "          ORBIT Lab v0.1.0          \n";

    std::cout
        << "       Satellite Observation        \n";

    std::cout
        << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(4);

        if (argc > 3)
        {
            throw std::invalid_argument(
                "Usage: orbit_engine "
                "[omm_csv] [start_utc]"
            );
        }

        // --------------------------------
        // 1. 위성 데이터 읽기
        // --------------------------------

        const std::string inputPath =
            argc >= 2
                ? argv[1]
                : "data/samples/iss.csv";

        const auto satellites =
            OMMParser::loadFromFile(
                inputPath
            );

        if (satellites.empty())
        {
            throw std::runtime_error(
                "No satellites loaded"
            );
        }

        // --------------------------------
        // 2. 관측자 설정
        // --------------------------------

        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        // --------------------------------
        // 3. 위성 통과 탐색 설정
        // --------------------------------

        PassSearchConfig passConfig;

        passConfig.minElevation = 10.0;
        passConfig.stepSeconds = 30.0;
        passConfig.timeTolerance = 0.1;

        // --------------------------------
        // 4. 광학 관측 설정
        // --------------------------------

        OpticalVisibilityConfig opticalConfig;

        opticalConfig.minElevation = 10.0;
        opticalConfig.maxSolarElevation = -6.0;
        opticalConfig.minIllumination = 0.1;
        opticalConfig.stepSeconds = 5.0;
        opticalConfig.timeTolerance = 0.1;

        // --------------------------------
        // 5. 관측 계획 생성기 초기화
        // --------------------------------

        ObservationPlanner planner(
            passConfig,
            opticalConfig
        );

        // 기본 시작 시각은 첫 번째 위성 Epoch
        SGP4Propagator reference;

        reference.initialize(
            satellites.front()
        );

        const auto start =
            argc >= 3
                ? TimeUtils::parseISO8601(argv[2])
                : reference.getEpoch();

        const auto end =
            TimeUtils::addMinutes(
                start,
                1440.0
            );

        // --------------------------------
        // 6. 설정 출력
        // --------------------------------

        std::cout << "[CONFIGURATION]\n";

        std::cout << "Input File: "
                  << inputPath
                  << "\n";

        std::cout << "Loaded Satellites: "
                  << satellites.size()
                  << "\n";

        std::cout << "Observer: "
                  << observer.getName()
                  << "\n";

        std::cout << "Start UTC: "
                  << TimeUtils::toISO8601(start)
                  << "\n";

        std::cout << "End UTC: "
                  << TimeUtils::toISO8601(end)
                  << "\n";

        std::cout << "Minimum Elevation: "
                  << opticalConfig.minElevation
                  << " deg\n";

        std::cout << "Maximum Solar Elevation: "
                  << opticalConfig.maxSolarElevation
                  << " deg\n";

        std::cout << "Minimum Illumination: "
                  << opticalConfig.minIllumination
                     * 100.0
                  << " %\n\n";

        // --------------------------------
        // 7. 관측 계획 생성
        // --------------------------------

        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        const auto plan =
            planner.generate(
                satellites,
                observer,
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
        // 8. 관측 계획 출력
        // --------------------------------

        if (plan.entries.empty())
        {
            std::cout
                << "No Optical Observation Candidates\n\n";
        }

        for (const auto& entry : plan.entries)
        {
            printEntry(entry);
        }

        // --------------------------------
        // 9. CSV 파일 저장
        // --------------------------------

        const std::filesystem::path outputPath =
            "data/processed/observation_plan.csv";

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
                "Cannot open observation CSV file"
            );
        }

        ObservationPlanner::writeCSV(
            plan,
            output
        );

        output.close();

        if (!output)
        {
            throw std::runtime_error(
                "Failed to close observation CSV file"
            );
        }

        // --------------------------------
        // 10. 최종 결과 출력
        // --------------------------------

        std::cout
            << "====================================\n";

        std::cout
            << "             SUMMARY                \n";

        std::cout
            << "====================================\n";

        std::cout << "Total Satellites: "
                  << plan.totalSatellites
                  << "\n";

        std::cout << "Total Geometric Passes: "
                  << plan.totalGeometricPasses
                  << "\n";

        std::cout << "Total Optical Windows: "
                  << plan.totalOpticalWindows
                  << "\n";

        std::cout << "Total Candidate Duration: "
                  << plan.getTotalDurationMinutes()
                  << " min\n";

        if (!plan.entries.empty())
        {
            const auto& best =
                plan.entries.front();

            std::cout << "Highest Ranked Satellite: "
                      << best.window.satelliteName
                      << "\n";

            std::cout << "Highest Score: "
                      << best.score.getTotalScore()
                      << " / 100\n";
        }

        std::cout << "Planning Time: "
                  << elapsed.count()
                  << " ms\n";

        std::cout << "CSV Export: SUCCESS\n";

        std::cout << "Output File: "
                  << outputPath.string()
                  << "\n";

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
