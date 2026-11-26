
#include <iostream>
#include <iomanip>
#include <vector>
#include <exception>
#include <algorithm>

#include "core/Vector3.hpp"
#include "satellite/TLEParser.hpp"
#include "propagation/SGP4Propagator.hpp"

using orbit::Vector3;
using orbit::TLEParser;
using orbit::SGP4Propagator;

// 테스트 기준 데이터
struct ReferenceState
{
    double minutes;

    Vector3 position;
    Vector3 velocity;
};

int main()
{
    constexpr double POSITION_TOLERANCE = 0.001;
    constexpr double VELOCITY_TOLERANCE = 0.000001;

    try
    {
        // Vallado SGP4 verification data
        const std::vector<ReferenceState> references
        {
            {
                0.0,
                Vector3(
                    7022.46529266,
                    -1400.08296755,
                    0.03995155
                ),
                Vector3(
                    1.893841015,
                    6.405893759,
                    4.534807250
                )
            },
            {
                360.0,
                Vector3(
                    -7154.03120202,
                    -3783.17682504,
                    -3536.19412294
                ),
                Vector3(
                    4.741887409,
                    -4.151817765,
                    -2.093935425
                )
            },
            {
                720.0,
                Vector3(
                    -7134.59340119,
                    6531.68641334,
                    3260.27186483
                ),
                Vector3(
                    -4.113793027,
                    -2.911922039,
                    -2.557327851
                )
            },
            {
                1080.0,
                Vector3(
                    5568.53901181,
                    4492.06992591,
                    3863.87641983
                ),
                Vector3(
                    -4.209106476,
                    5.159719888,
                    2.744852980
                )
            }
        };

        // TLE 파일 읽기
        const auto records =
            TLEParser::loadFromFile(
                "data/samples/vanguard1.tle"
            );

        SGP4Propagator propagator;

        propagator.initialize(records.at(0));

        std::size_t passed = 0;
        std::size_t failed = 0;

        double maxPositionError = 0.0;
        double maxVelocityError = 0.0;

        std::cout << "====================================\n";
        std::cout << "       SGP4 Verification Test       \n";
        std::cout << "====================================\n\n";

        std::cout << std::fixed
                  << std::setprecision(12);

        // 각 기준 시각의 궤도 계산
        for (const auto& reference : references)
        {
            const auto state =
                propagator.propagateMinutes(
                    reference.minutes
                );

            // 위치 벡터 오차
            const double positionError =
                state.position.distanceTo(
                    reference.position
                );

            // 속도 벡터 오차
            const double velocityError =
                state.velocity.distanceTo(
                    reference.velocity
                );

            maxPositionError = std::max(
                maxPositionError,
                positionError
            );

            maxVelocityError = std::max(
                maxVelocityError,
                velocityError
            );

            const bool success =
                positionError <= POSITION_TOLERANCE &&
                velocityError <= VELOCITY_TOLERANCE;

            std::cout << "[TEST +"
                      << reference.minutes
                      << " MIN]\n";

            std::cout << "Position Error: "
                      << positionError
                      << " km\n";

            std::cout << "Velocity Error: "
                      << velocityError
                      << " km/s\n";

            if (success)
            {
                ++passed;
                std::cout << "Result: PASS\n\n";
            }
            else
            {
                ++failed;
                std::cout << "Result: FAIL\n\n";
            }
        }

        // 전체 테스트 결과
        std::cout << "====================================\n";
        std::cout << "             SUMMARY                \n";
        std::cout << "====================================\n";

        std::cout << "Total Tests: "
                  << references.size() << "\n";

        std::cout << "Passed: "
                  << passed << "\n";

        std::cout << "Failed: "
                  << failed << "\n";

        std::cout << "Max Position Error: "
                  << maxPositionError
                  << " km\n";

        std::cout << "Max Velocity Error: "
                  << maxVelocityError
                  << " km/s\n";

        return failed == 0 ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }
}
