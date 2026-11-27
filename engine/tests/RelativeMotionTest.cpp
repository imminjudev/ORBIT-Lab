
#include <iostream>
#include <cmath>
#include <limits>
#include <string>
#include <stdexcept>
#include <exception>

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

#include "satellite/SatelliteState.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionEvent.hpp"

using namespace orbit;

// 실수 비교
bool nearlyEqual(
    double actual,
    double expected,
    double tolerance = 1e-8
)
{
    return std::abs(actual - expected)
        <= tolerance;
}

// 테스트용 위성 상태 생성
SatelliteState createState(
    int noradId,
    const Vector3& position,
    const Vector3& velocity,
    const TimeUtils::TimePoint& time
)
{
    SatelliteState state;

    state.noradId = noradId;
    state.position = position;
    state.velocity = velocity;
    state.timestamp = time;

    return state;
}

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    // 테스트 결과 출력
    auto check =
        [&](const std::string& name,
            bool success)
    {
        ++total;

        if (success)
        {
            ++passed;
        }

        std::cout
            << "[" << name << "] "
            << (success ? "PASS" : "FAIL")
            << "\n";
    };

    try
    {
        const auto time =
            TimeUtils::parseISO8601(
                "2026-11-27T00:00:00Z"
            );

        // 기준 위성
        const auto primary =
            createState(
                10001,
                Vector3(7000.0, 0.0, 0.0),
                Vector3(0.0, 7.0, 0.0),
                time
            );

        // --------------------------------
        // 1. 접근 상태 테스트
        // --------------------------------

        const auto approaching =
            createState(
                10002,
                Vector3(7100.0, 0.0, 0.0),
                Vector3(-2.0, 7.0, 0.0),
                time
            );

        const auto approachResult =
            RelativeMotionCalculator::calculate(
                primary,
                approaching
            );

        check(
            "APPROACHING",
            nearlyEqual(
                approachResult.distance,
                100.0
            ) &&
            nearlyEqual(
                approachResult.relativeSpeed,
                2.0
            ) &&
            approachResult.rangeRate.has_value() &&
            nearlyEqual(
                *approachResult.rangeRate,
                -2.0
            ) &&
            approachResult.isApproaching()
        );

        // --------------------------------
        // 2. 이탈 상태 테스트
        // --------------------------------

        const auto separating =
            createState(
                10002,
                Vector3(7100.0, 0.0, 0.0),
                Vector3(3.0, 7.0, 0.0),
                time
            );

        const auto separateResult =
            RelativeMotionCalculator::calculate(
                primary,
                separating
            );

        check(
            "SEPARATING",
            nearlyEqual(
                separateResult.distance,
                100.0
            ) &&
            nearlyEqual(
                separateResult.relativeSpeed,
                3.0
            ) &&
            separateResult.rangeRate.has_value() &&
            nearlyEqual(
                *separateResult.rangeRate,
                3.0
            ) &&
            separateResult.isSeparating()
        );

        // --------------------------------
        // 3. 수직 상대 운동 테스트
        // --------------------------------

        const auto perpendicular =
            createState(
                10002,
                Vector3(7100.0, 0.0, 0.0),
                Vector3(0.0, 9.0, 0.0),
                time
            );

        const auto perpendicularResult =
            RelativeMotionCalculator::calculate(
                primary,
                perpendicular
            );

        check(
            "PERPENDICULAR MOTION",
            nearlyEqual(
                perpendicularResult.relativeSpeed,
                2.0
            ) &&
            perpendicularResult.rangeRate.has_value() &&
            nearlyEqual(
                *perpendicularResult.rangeRate,
                0.0
            ) &&
            perpendicularResult.motionState ==
                MotionState::StationaryRange
        );

        // --------------------------------
        // 4. 동일 속도 테스트
        // --------------------------------

        const auto sameVelocity =
            createState(
                10002,
                Vector3(7100.0, 0.0, 0.0),
                primary.velocity,
                time
            );

        const auto sameVelocityResult =
            RelativeMotionCalculator::calculate(
                primary,
                sameVelocity
            );

        check(
            "ZERO RELATIVE VELOCITY",
            nearlyEqual(
                sameVelocityResult.relativeSpeed,
                0.0
            ) &&
            sameVelocityResult.rangeRate.has_value() &&
            nearlyEqual(
                *sameVelocityResult.rangeRate,
                0.0
            )
        );

        // --------------------------------
        // 5. 동일 위치 테스트
        // --------------------------------

        const auto samePosition =
            createState(
                10002,
                primary.position,
                Vector3(1.0, 7.0, 0.0),
                time
            );

        const auto samePositionResult =
            RelativeMotionCalculator::calculate(
                primary,
                samePosition
            );

        check(
            "COINCIDENT POSITION",
            nearlyEqual(
                samePositionResult.distance,
                0.0
            ) &&
            nearlyEqual(
                samePositionResult.relativeSpeed,
                1.0
            ) &&
            !samePositionResult.rangeRate.has_value() &&
            samePositionResult.motionState ==
                MotionState::Undefined
        );

        // --------------------------------
        // 6. 3차원 상대 운동 테스트
        // --------------------------------

        const auto threeDimensional =
            createState(
                10002,
                Vector3(7003.0, 4.0, 12.0),
                Vector3(3.0, 11.0, 12.0),
                time
            );

        const auto threeDimensionalResult =
            RelativeMotionCalculator::calculate(
                primary,
                threeDimensional
            );

        check(
            "3D RELATIVE MOTION",
            nearlyEqual(
                threeDimensionalResult.distance,
                13.0
            ) &&
            nearlyEqual(
                threeDimensionalResult.relativeSpeed,
                13.0
            ) &&
            threeDimensionalResult.rangeRate.has_value() &&
            nearlyEqual(
                *threeDimensionalResult.rangeRate,
                13.0
            )
        );

        // --------------------------------
        // 7. 위성 순서 대칭성 테스트
        // --------------------------------

        const auto reversed =
            RelativeMotionCalculator::calculate(
                approaching,
                primary
            );

        check(
            "PAIR SYMMETRY",
            nearlyEqual(
                reversed.distance,
                approachResult.distance
            ) &&
            nearlyEqual(
                reversed.relativeSpeed,
                approachResult.relativeSpeed
            ) &&
            reversed.rangeRate.has_value() &&
            nearlyEqual(
                *reversed.rangeRate,
                *approachResult.rangeRate
            ) &&
            reversed.motionState ==
                approachResult.motionState &&
            nearlyEqual(
                (
                    reversed.relativePosition
                    + approachResult.relativePosition
                ).magnitude(),
                0.0
            )
        );

        // --------------------------------
        // 8. 서로 다른 시각 입력 테스트
        // --------------------------------

        bool timestampRejected = false;

        try
        {
            auto invalid = approaching;

            invalid.timestamp =
                TimeUtils::addMinutes(
                    time,
                    1.0
                );

            RelativeMotionCalculator::calculate(
                primary,
                invalid
            );
        }
        catch (const std::invalid_argument&)
        {
            timestampRejected = true;
        }

        check(
            "TIMESTAMP MISMATCH",
            timestampRejected
        );

        // --------------------------------
        // 9. 동일 위성 비교 테스트
        // --------------------------------

        bool selfComparisonRejected = false;

        try
        {
            RelativeMotionCalculator::calculate(
                primary,
                primary
            );
        }
        catch (const std::invalid_argument&)
        {
            selfComparisonRejected = true;
        }

        check(
            "SELF COMPARISON",
            selfComparisonRejected
        );

        // --------------------------------
        // 10. 잘못된 수치 입력 테스트
        // --------------------------------

        bool invalidNumericRejected = false;

        try
        {
            auto invalid = approaching;

            invalid.position = Vector3(
                std::numeric_limits<double>
                    ::quiet_NaN(),
                0.0,
                0.0
            );

            RelativeMotionCalculator::calculate(
                primary,
                invalid
            );
        }
        catch (const std::invalid_argument&)
        {
            invalidNumericRejected = true;
        }

        check(
            "INVALID NUMERIC INPUT",
            invalidNumericRejected
        );

        // --------------------------------
        // 11. 근접 접근 후보 판정 테스트
        // --------------------------------

        ConjunctionEvent event;

        event.primaryNoradId = 10001;
        event.secondaryNoradId = 10002;

        event.closestApproach =
            approachResult;

        event.screeningThresholdKm = 150.0;

        const bool inside =
            event.isWithinThreshold();

        event.screeningThresholdKm = 50.0;

        const bool outside =
            !event.isWithinThreshold();

        check(
            "CONJUNCTION THRESHOLD",
            inside && outside &&
            event.getMissDistance().has_value() &&
            nearlyEqual(
                *event.getMissDistance(),
                100.0
            )
        );

        // --------------------------------
        // 12. 미계산 근접 접근 결과 테스트
        // --------------------------------

        const ConjunctionEvent emptyEvent;

        check(
            "EMPTY CONJUNCTION EVENT",
            !emptyEvent.getTCA().has_value() &&
            !emptyEvent.getMissDistance().has_value() &&
            !emptyEvent.isWithinThreshold()
        );

        // 최종 결과
        std::cout << "\n";
        std::cout
            << "====================================\n";
        std::cout
            << "      RELATIVE MOTION SUMMARY      \n";
        std::cout
            << "====================================\n";

        std::cout << "Passed: "
                  << passed
                  << " / "
                  << total
                  << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}
