
#include <iostream>
#include <iomanip>
#include <exception>
#include <cmath>
#include <vector>
#include <string>

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

#include "astronomy/EclipseCalculator.hpp"

using namespace orbit;

struct EclipseTestCase
{
    std::string name;

    Vector3 satellitePosition;

    EclipseType expectedType;

    double minimumFraction;
    double maximumFraction;
};

int main()
{
    try
    {
        const auto time =
            TimeUtils::parseISO8601(
                "2000-01-01T12:00:00Z"
            );

        // 태양은 +X 방향에 있다고 가정
        const Vector3 sun(
            149597870.7,
            0.0,
            0.0
        );

        const std::vector<EclipseTestCase> tests
        {
            {
                "SUNLIT",
                Vector3(6800.0, 0.0, 0.0),
                EclipseType::Sunlit,
                1.0,
                1.0
            },
            {
                "UMBRA",
                Vector3(-6800.0, 0.0, 0.0),
                EclipseType::Umbra,
                0.0,
                0.0
            },
            {
                "SIDE SUNLIT",
                Vector3(0.0, 6800.0, 0.0),
                EclipseType::Sunlit,
                1.0,
                1.0
            },
            {
                "PENUMBRA",
                Vector3(-6800.0, 6378.0, 0.0),
                EclipseType::Penumbra,
                0.01,
                0.99
            },
            {
                "ANTUMBRA",
                Vector3(-2000000.0, 0.0, 0.0),
                EclipseType::Antumbra,
                0.01,
                0.99
            }
        };

        std::size_t passed = 0;

        std::cout << std::fixed
                  << std::setprecision(8);

        std::cout
            << "====================================\n";

        std::cout
            << "       Eclipse Verification Test    \n";

        std::cout
            << "====================================\n\n";

        for (const auto& test : tests)
        {
            const auto state =
                EclipseCalculator::calculate(
                    test.satellitePosition,
                    sun,
                    time
                );

            const bool success =
                state.type == test.expectedType &&
                std::isfinite(
                    state.illuminationFraction
                ) &&
                state.illuminationFraction
                    >= test.minimumFraction &&
                state.illuminationFraction
                    <= test.maximumFraction;

            if (success)
            {
                ++passed;
            }

            std::cout << "["
                      << test.name
                      << "]\n";

            std::cout << "Expected: "
                      << EclipseCalculator::typeToString(
                             test.expectedType
                         )
                      << "\n";

            std::cout << "Actual: "
                      << EclipseCalculator::typeToString(
                             state.type
                         )
                      << "\n";

            std::cout << "Illumination: "
                      << state.illuminationFraction
                         * 100.0
                      << " %\n";

            std::cout << "Result: "
                      << (success
                          ? "PASS"
                          : "FAIL")
                      << "\n\n";
        }

        // 잘못된 입력에 대한 예외 테스트
        bool invalidInputPassed = false;

        try
        {
            EclipseCalculator::calculate(
                Vector3(0.0, 0.0, 0.0),
                sun,
                time
            );
        }
        catch (const std::invalid_argument&)
        {
            invalidInputPassed = true;
        }

        std::cout << "[INVALID INPUT TEST]\n";

        std::cout << "Result: "
                  << (invalidInputPassed
                      ? "PASS"
                      : "FAIL")
                  << "\n\n";

        std::cout
            << "====================================\n";

        std::cout
            << "             SUMMARY                \n";

        std::cout
            << "====================================\n";

        std::cout << "Passed: "
                  << passed
                  << " / "
                  << tests.size()
                  << "\n";

        std::cout << "Invalid Input Test: "
                  << (invalidInputPassed
                      ? "PASS"
                      : "FAIL")
                  << "\n";

        return passed == tests.size() &&
               invalidInputPassed
                   ? 0
                   : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
