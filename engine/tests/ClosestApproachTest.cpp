
#include <iostream>
#include <cmath>
#include <string>
#include <vector>
#include <stdexcept>
#include <exception>
#include <chrono>

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

#include "satellite/OMMParser.hpp"
#include "satellite/SatelliteState.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"

using namespace orbit;

// 경과 시간 계산
double secondsBetween(
    const TimeUtils::TimePoint& start,
    const TimeUtils::TimePoint& end
)
{
    return std::chrono::duration<double>(
        end - start
    ).count();
}

// 정답을 알고 있는 가상 상대 운동 함수
ClosestApproachRefiner::Evaluator createEvaluator(
    const TimeUtils::TimePoint& origin,
    double expectedTCA,
    double missDistance
)
{
    return [=](const TimeUtils::TimePoint& time)
    {
        const double t =
            secondsBetween(origin, time);

        SatelliteState primary;
        SatelliteState secondary;

        primary.noradId = 10001;
        secondary.noradId = 10002;

        primary.timestamp = time;
        secondary.timestamp = time;

        primary.position =
            Vector3(7000.0, 7.0 * t, 0.0);

        primary.velocity =
            Vector3(0.0, 7.0, 0.0);

        secondary.position =
            primary.position +
            Vector3(
                2.0 * (t - expectedTCA),
                missDistance,
                0.0
            );

        secondary.velocity =
            primary.velocity +
            Vector3(2.0, 0.0, 0.0);

        return RelativeMotionCalculator::calculate(
            primary,
            secondary
        );
    };
}

// 0초, 10초, 20초의 샘플 생성
ConjunctionScanResult createScan(
    const ConjunctionDetector& detector,
    const ClosestApproachRefiner::Evaluator& evaluator,
    const TimeUtils::TimePoint& origin
)
{
    std::vector<RelativeMotion> samples;

    for (int i = 0; i <= 2; ++i)
    {
        const auto time =
            origin + std::chrono::seconds(i * 10);

        samples.push_back(evaluator(time));
    }

    return detector.analyzeSamples(samples);
}

int main()
{
    std::size_t total = 0;
    std::size_t passed = 0;

    auto check =
        [&](const std::string& name, bool success)
    {
        ++total;

        if (success)
        {
            ++passed;
        }

        std::cout << "[" << name << "] "
                  << (success ? "PASS" : "FAIL")
                  << "\n";
    };

    try
    {
        const auto origin =
            TimeUtils::parseISO8601(
                "2026-11-27T00:00:00Z"
            );

        ConjunctionSearchConfig config;

        config.stepSeconds = 10.0;
        config.screeningThresholdKm = 4.0;
        config.timeTolerance = 0.1;

        ConjunctionDetector detector(config);

        ClosestApproachRefiner refiner(
            config.timeTolerance
        );

        const auto evaluator =
            createEvaluator(origin, 7.3, 3.0);

        const auto scan =
            createScan(detector, evaluator, origin);

        const auto& candidate =
            scan.localMinima.at(0);

        // 1. 삼분 탐색
        const auto ternary =
            refiner.refine(
                scan,
                candidate,
                evaluator,
                RefinementMethod::TernarySearch
            );

        const double ternaryTCA =
            secondsBetween(
                origin,
                ternary.event.getTCA().value()
            );

        check(
            "TERNARY SEARCH",
            ternary.converged &&
            ternary.finalIntervalSeconds <= 0.1 &&
            std::abs(ternaryTCA - 7.3) <= 0.1 &&
            std::abs(
                ternary.event.getMissDistance().value()
                - 3.0
            ) < 0.01
        );

        // 2. 이분법
        const auto bisection =
            refiner.refine(
                scan,
                candidate,
                evaluator,
                RefinementMethod::Bisection
            );

        const double bisectionTCA =
            secondsBetween(
                origin,
                bisection.event.getTCA().value()
            );

        check(
            "BISECTION SEARCH",
            bisection.converged &&
            !bisection.usedFallback &&
            bisection.method ==
                RefinementMethod::Bisection &&
            std::abs(bisectionTCA - 7.3) <= 0.1 &&
            std::abs(
                bisection.event.getMissDistance().value()
                - 3.0
            ) < 0.01
        );

        // 3. 기준 거리 밖의 최소 샘플 정밀화
        check(
            "RECOVER MISSED THRESHOLD",
            scan.screeningWindows.empty() &&
            scan.getMinimum().distance > 4.0 &&
            ternary.event.isWithinThreshold() &&
            bisection.event.isWithinThreshold()
        );

        // 4. 기존 최소 샘플보다 개선됐는지 확인
        check(
            "MINIMUM DISTANCE IMPROVEMENT",
            ternary.getDistanceImprovement() > 0.0 &&
            bisection.getDistanceImprovement() > 0.0
        );

        // 5. 두 알고리즘의 결과 일치 여부
        check(
            "METHOD AGREEMENT",
            std::abs(
                ternaryTCA - bisectionTCA
            ) <= 0.1 &&
            std::abs(
                ternary.event.getMissDistance().value() -
                bisection.event.getMissDistance().value()
            ) < 0.01
        );

        // 6. 탐색 범위 밖에 실제 최솟값이 있는 경우
        const auto boundaryEvaluator =
            createEvaluator(origin, -2.0, 3.0);

        const auto boundaryScan =
            createScan(
                detector,
                boundaryEvaluator,
                origin
            );

        const auto boundary =
            refiner.refine(
                boundaryScan,
                boundaryScan.localMinima.at(0),
                boundaryEvaluator,
                RefinementMethod::Bisection
            );

        check(
            "BOUNDARY MINIMUM AND FALLBACK",
            boundary.usedFallback &&
            boundary.converged &&
            boundary.method ==
                RefinementMethod::TernarySearch &&
            boundary.event.minimumAtBoundary &&
            boundary.event.getTCA().value() == origin
        );

        // 7. 동일 위치를 통과하는 가상 상대 운동
        const auto zeroEvaluator =
            createEvaluator(origin, 7.3, 0.0);

        const auto zeroScan =
            createScan(detector, zeroEvaluator, origin);

        const auto zero =
            refiner.refine(
                zeroScan,
                zeroScan.localMinima.at(0),
                zeroEvaluator,
                RefinementMethod::Bisection
            );

        check(
            "ZERO DISTANCE CROSSING",
            zero.converged &&
            zero.event.getMissDistance().value() < 0.1 &&
            std::abs(
                secondsBetween(
                    origin,
                    zero.event.getTCA().value()
                ) - 7.3
            ) <= 0.1
        );

        // 8. 일정한 거리 함수
        ClosestApproachRefiner::Evaluator flatEvaluator =
            [](const TimeUtils::TimePoint& time)
        {
            SatelliteState first;
            SatelliteState second;

            first.noradId = 10001;
            second.noradId = 10002;

            first.timestamp = time;
            second.timestamp = time;

            first.position =
                Vector3(7000.0, 0.0, 0.0);

            second.position =
                Vector3(7000.0, 3.0, 0.0);

            first.velocity =
                Vector3(0.0, 7.0, 0.0);

            second.velocity = first.velocity;

            return RelativeMotionCalculator::calculate(
                first,
                second
            );
        };

        const auto flatScan =
            createScan(
                detector,
                flatEvaluator,
                origin
            );

        const auto flat =
            refiner.refine(
                flatScan,
                flatScan.localMinima.at(0),
                flatEvaluator
            );

        check(
            "SAMPLED PLATEAU",
            flat.method ==
                RefinementMethod::SampledPlateau &&
            flat.evaluations == 0 &&
            !flat.converged &&
            !flat.event.refined &&
            flat.event.getMissDistance().value() == 3.0
        );

        // 9. 잘못된 허용 오차 입력
        bool invalidToleranceRejected = false;

        try
        {
            const ClosestApproachRefiner invalid(0.0);

            (void)invalid;
        }
        catch (const std::invalid_argument&)
        {
            invalidToleranceRejected = true;
        }

        check(
            "INVALID TIME TOLERANCE",
            invalidToleranceRejected
        );

        // 10. 실제 SGP4 데이터 연동
        //
        // 같은 궤도 요소를 가진 별도 가상 객체
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        auto first = records.at(0);
        auto second = first;

        second.noradId = first.noradId + 1;
        second.name = "SYNTHETIC COPY";

        SGP4Propagator primary;
        SGP4Propagator secondary;

        primary.initialize(first);
        secondary.initialize(second);

        const auto start = primary.getEpoch();

        const auto end =
            start + std::chrono::seconds(60);

        const auto integrationScan =
            detector.scan(
                primary,
                secondary,
                start,
                end
            );

        const auto integration =
            refiner.refine(
                integrationScan,
                integrationScan.localMinima.at(0),

                [&](const TimeUtils::TimePoint& time)
                {
                    return RelativeMotionCalculator::evaluate(
                        primary,
                        secondary,
                        time
                    );
                }
            );

        check(
            "SGP4 PLATEAU INTEGRATION",
            integrationScan.getSampleCount() == 7 &&
            integrationScan.localMinima.size() == 1 &&
            integration.method ==
                RefinementMethod::SampledPlateau &&
            integration.event.getMissDistance().value()
                <= 1e-9
        );

        std::cout << "\n";

        std::cout << "Expected TCA: 7.3 sec\n";
        std::cout << "Ternary TCA: "
                  << ternaryTCA << " sec\n";

        std::cout << "Bisection TCA: "
                  << bisectionTCA << " sec\n";

        std::cout << "Ternary evaluations: "
                  << ternary.evaluations << "\n";

        std::cout << "Bisection evaluations: "
                  << bisection.evaluations << "\n";

        std::cout
            << "\n====================================\n"
            << "      CLOSEST APPROACH SUMMARY\n"
            << "====================================\n";

        std::cout << "Passed: "
                  << passed << " / " << total
                  << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }
}
