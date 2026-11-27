
#include <iostream>
#include <iomanip>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"

using namespace orbit;

// NORAD ID를 이용한 위성 검색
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
                return satellite.noradId
                    == noradId;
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
int parseNoradId(
    const std::string& text
)
{
    std::size_t consumed = 0;

    const int id =
        std::stoi(text, &consumed);

    if (consumed != text.size() ||
        id <= 0)
    {
        throw std::invalid_argument(
            "Invalid NORAD ID: " + text
        );
    }

    return id;
}

// 벡터 출력
void printVector(
    const Vector3& vector
)
{
    std::cout << "("
              << vector.getX() << ", "
              << vector.getY() << ", "
              << vector.getZ() << ")";
}

// 상대 운동 정보 출력
void printRelativeMotion(
    const RelativeMotion& motion
)
{
    std::cout << "UTC: "
              << TimeUtils::toISO8601(
                     motion.timestamp
                 )
              << "\n";

    std::cout << "Primary NORAD ID: "
              << motion.primaryNoradId
              << "\n";

    std::cout << "Secondary NORAD ID: "
              << motion.secondaryNoradId
              << "\n";

    std::cout << "Relative Position: ";

    printVector(
        motion.relativePosition
    );

    std::cout << " km\n";

    std::cout << "Relative Velocity: ";

    printVector(
        motion.relativeVelocity
    );

    std::cout << " km/s\n";

    std::cout << "Separation Distance: "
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
              << "\n\n";
}

int main(int argc, char* argv[])
{
    std::cout
        << "====================================\n";
    std::cout
        << "          ORBIT Lab v0.2.0          \n";
    std::cout
        << "     Satellite Relative Motion     \n";
    std::cout
        << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(8);

        if (argc > 5 || argc == 3)
        {
            throw std::invalid_argument(
                "Usage: conjunction_engine "
                "[omm_csv] "
                "[primary_id secondary_id] "
                "[utc]"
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

        // --------------------------------
        // 2. 위성 데이터 읽기
        // --------------------------------

        const auto satellites =
            OMMParser::loadFromFile(
                inputPath
            );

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

        primaryPropagator.initialize(
            primary
        );

        secondaryPropagator.initialize(
            secondary
        );

        // 기본 시각은 두 Epoch 중 늦은 시각
        const auto time =
            argc >= 5
                ? TimeUtils::parseISO8601(argv[4])
                : std::max(
                    primaryPropagator.getEpoch(),
                    secondaryPropagator.getEpoch()
                );

        // --------------------------------
        // 4. 위성 정보 출력
        // --------------------------------

        std::cout << "[CONFIGURATION]\n";

        std::cout << "Input: "
                  << inputPath
                  << "\n";

        std::cout << "Primary: "
                  << primary.name
                  << "\n";

        std::cout << "Primary Epoch: "
                  << TimeUtils::toISO8601(
                         primaryPropagator.getEpoch()
                     )
                  << "\n";

        std::cout << "Secondary: "
                  << secondary.name
                  << "\n";

        std::cout << "Secondary Epoch: "
                  << TimeUtils::toISO8601(
                         secondaryPropagator.getEpoch()
                     )
                  << "\n";

        std::cout << "Evaluation UTC: "
                  << TimeUtils::toISO8601(time)
                  << "\n";

        std::cout << "Coordinate Frame: TEME\n\n";

        // --------------------------------
        // 5. 상대 운동 계산
        // --------------------------------

        const auto benchmarkStart =
            std::chrono::steady_clock::now();

        const auto motion =
            RelativeMotionCalculator::evaluate(
                primaryPropagator,
                secondaryPropagator,
                time
            );

        const auto benchmarkEnd =
            std::chrono::steady_clock::now();

        const std::chrono::duration<
            double, std::micro
        > elapsed =
            benchmarkEnd - benchmarkStart;

        std::cout << "[RELATIVE MOTION]\n";

        printRelativeMotion(
            motion
        );

        // --------------------------------
        // 6. 1초 후 상대 운동 계산
        // --------------------------------

        const auto nextTime =
            TimeUtils::addMinutes(
                time,
                1.0 / 60.0
            );

        const auto nextMotion =
            RelativeMotionCalculator::evaluate(
                primaryPropagator,
                secondaryPropagator,
                nextTime
            );

        const double actualInterval =
            TimeUtils::minutesBetween(
                time,
                nextTime
            ) * 60.0;

        std::cout << "[ONE SECOND LATER]\n";

        printRelativeMotion(
            nextMotion
        );

        // --------------------------------
        // 7. 실제 거리 변화량 출력
        // --------------------------------

        const double distanceChange =
            nextMotion.distance
            - motion.distance;

        std::cout << "[DISTANCE COMPARISON]\n";

        std::cout << "Initial Distance: "
                  << motion.distance
                  << " km\n";

        std::cout << "Next Distance: "
                  << nextMotion.distance
                  << " km\n";

        std::cout << "Distance Change: "
                  << distanceChange
                  << " km\n";

        if (motion.rangeRate.has_value())
        {
            std::cout << "Linear Estimated Change: "
                      << *motion.rangeRate
                           * actualInterval
                      << " km\n";
        }

        std::cout << "Execution Time: "
                  << elapsed.count()
                  << " us\n";

        std::cout
            << "\nNOTE: Relative motion only. "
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
