
#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <exception>
#include <utility>

#include "core/TimeUtils.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"

using namespace orbit;

// 알고리즘 성능 측정 결과
struct RefinementBenchmark
{
    std::vector<RefinementResult> results;

    std::size_t bestIndex{0};

    std::size_t evaluations{0};
    std::size_t iterations{0};

    std::size_t fallbackCount{0};
    std::size_t plateauCount{0};
    std::size_t unconvergedCount{0};

    std::size_t screeningCandidates{0};

    double elapsedMilliseconds{0.0};

    const RefinementResult& getBest() const
    {
        return results.at(bestIndex);
    }
};

// 경과 시간 (milliseconds)
double elapsedMilliseconds(
    const std::chrono::steady_clock::time_point& start,
    const std::chrono::steady_clock::time_point& end
)
{
    return std::chrono::duration<double, std::milli>(
        end - start
    ).count();
}

// 경과 시간 (seconds)
double secondsBetween(
    const TimeUtils::TimePoint& start,
    const TimeUtils::TimePoint& end
)
{
    return std::chrono::duration<double>(
        end - start
    ).count();
}

// NORAD ID 파싱
int parseNoradId(const std::string& text)
{
    std::size_t consumed = 0;

    const int id = std::stoi(text, &consumed);

    if (consumed != text.size() || id <= 0)
    {
        throw std::invalid_argument(
            "Invalid NORAD ID: " + text
        );
    }

    return id;
}

// 양수 실수 파싱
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

// NORAD ID로 위성 검색
const OMM& findSatellite(
    const std::vector<OMM>& satellites,
    int noradId
)
{
    const auto found =
        std::find_if(
            satellites.begin(),
            satellites.end(),

            [noradId](const OMM& satellite)
            {
                return satellite.noradId == noradId;
            }
        );

    if (found == satellites.end())
    {
        throw std::runtime_error(
            "Satellite not found: " +
            std::to_string(noradId)
        );
    }

    return *found;
}

// 상대 운동 정보 출력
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

    if (motion.rangeRate)
    {
        std::cout << *motion.rangeRate
                  << " km/s\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }
}

// 모든 지역 최솟값 후보에 정밀 탐색 적용
RefinementBenchmark runRefinement(
    const ConjunctionScanResult& scan,
    const ClosestApproachRefiner& refiner,
    const ClosestApproachRefiner::Evaluator& evaluator,
    RefinementMethod method,
    const std::string& primaryName,
    const std::string& secondaryName
)
{
    RefinementBenchmark benchmark;

    if (scan.localMinima.empty())
    {
        throw std::runtime_error(
            "No local minimum candidates"
        );
    }

    benchmark.results.reserve(
        scan.localMinima.size()
    );

    const auto timerStart =
        std::chrono::steady_clock::now();

    for (const auto& candidate : scan.localMinima)
    {
        auto result =
            refiner.refine(
                scan,
                candidate,
                evaluator,
                method
            );

        result.event.primaryName = primaryName;
        result.event.secondaryName = secondaryName;

        benchmark.evaluations +=
            result.evaluations;

        benchmark.iterations +=
            result.iterations;

        if (result.usedFallback)
        {
            ++benchmark.fallbackCount;
        }

        if (
            result.method ==
                RefinementMethod::SampledPlateau
        )
        {
            ++benchmark.plateauCount;
        }
        else if (!result.converged)
        {
            ++benchmark.unconvergedCount;
        }

        // 수렴한 결과만 정밀 근접 후보로 집계
        if (result.converged &&
            result.event.isWithinThreshold())
        {
            ++benchmark.screeningCandidates;
        }

        benchmark.results.push_back(
            std::move(result)
        );

        const std::size_t currentIndex =
            benchmark.results.size() - 1;

        const double currentDistance =
            benchmark.results[currentIndex]
                .event.getMissDistance().value();

        const double bestDistance =
            benchmark.results[benchmark.bestIndex]
                .event.getMissDistance().value();

        if (currentDistance < bestDistance)
        {
            benchmark.bestIndex = currentIndex;
        }
    }

    const auto timerEnd =
        std::chrono::steady_clock::now();

    benchmark.elapsedMilliseconds =
        elapsedMilliseconds(
            timerStart,
            timerEnd
        );

    return benchmark;
}

// 알고리즘별 정밀 탐색 결과 출력
void printBenchmark(
    const std::string& label,
    const RefinementBenchmark& benchmark,
    const ConjunctionScanResult& coarseScan,
    double coarseMilliseconds,
    const RelativeMotion& reference,
    double referenceMilliseconds
)
{
    const auto& best =
        benchmark.getBest();

    const auto& motion =
        best.event.closestApproach.value();

    const std::size_t totalEvaluations =
        coarseScan.getSampleCount() +
        benchmark.evaluations;

    const double totalMilliseconds =
        coarseMilliseconds +
        benchmark.elapsedMilliseconds;

    std::cout
        << "\n====================================\n"
        << label << "\n"
        << "====================================\n";

    std::cout << "Actual Best Method: "
              << ClosestApproachRefiner::methodToString(
                     best.method
                 )
              << "\n";

    printMotion(motion);

    std::cout << std::boolalpha;

    std::cout << "Converged: "
              << best.converged
              << "\n";

    std::cout << "Minimum At Boundary: "
              << best.event.minimumAtBoundary
              << "\n";

    std::cout << "Final Interval: "
              << best.finalIntervalSeconds
              << " sec\n";

    std::cout << "Coarse Distance: "
              << best.coarseMinimum.distance
              << " km\n";

    std::cout << "Distance Improvement: "
              << best.getDistanceImprovement()
              << " km\n";

    std::cout << "Within Threshold: "
              << best.event.isWithinThreshold()
              << "\n";

    std::cout << "Refined Screening Candidates: "
              << benchmark.screeningCandidates
              << "\n";

    std::cout << "Fallback Count: "
              << benchmark.fallbackCount
              << "\n";

    std::cout << "Sampled Plateaus: "
              << benchmark.plateauCount
              << "\n";

    std::cout << "Unconverged Searches: "
              << benchmark.unconvergedCount
              << "\n";

    std::cout << "Refinement Iterations: "
              << benchmark.iterations
              << "\n";

    std::cout << "Additional Pair Evaluations: "
              << benchmark.evaluations
              << "\n";

    std::cout << "Total Pair Evaluations: "
              << totalEvaluations
              << "\n";

    std::cout << "Total SGP4 Evaluations: "
              << totalEvaluations * 2
              << "\n";

    std::cout << "Refinement Time: "
              << benchmark.elapsedMilliseconds
              << " ms\n";

    std::cout << "Combined Search Time: "
              << totalMilliseconds
              << " ms\n";

    // 비교용 1초 샘플과의 차이
    std::cout << "Distance Delta vs 1s: "
              << motion.distance - reference.distance
              << " km\n";

    // 평탄 구간에서는 유일한 TCA가 정의되지 않음
    if (best.method != RefinementMethod::SampledPlateau)
    {
        std::cout << "Time Delta vs 1s: "
                  << secondsBetween(
                         reference.timestamp,
                         motion.timestamp
                     )
                  << " sec\n";
    }

    if (totalMilliseconds > 0.0)
    {
        std::cout << "Speedup vs 1s: "
                  << referenceMilliseconds /
                     totalMilliseconds
                  << " x\n";
    }

    // 기준 거리 이내로 정밀화된 후보 출력
    std::cout << "\n[SCREENING CANDIDATES]\n";

    for (const auto& result : benchmark.results)
    {
        if (!result.converged ||
            !result.event.isWithinThreshold())
        {
            continue;
        }

        std::cout
            << TimeUtils::toISO8601(
                   result.event.getTCA().value()
               )
            << " | Distance: "
            << result.event.getMissDistance().value()
            << " km | Relative Speed: "
            << result.event.getRelativeSpeed().value()
            << " km/s\n";
    }

    if (benchmark.plateauCount > 0)
    {
        std::cout
            << "NOTE: Sampled plateaus are unresolved.\n"
            << "Check orbital data and object association.\n";
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout << std::fixed
                  << std::setprecision(8);

        std::cout
            << "====================================\n"
            << "          ORBIT Lab v0.2.0\n"
            << "       Closest Approach Engine\n"
            << "====================================\n\n";

        if (argc > 8 || argc == 3)
        {
            throw std::invalid_argument(
                "Usage: tca_engine "
                "[omm_csv] [primary_id secondary_id] "
                "[start_utc] [duration_hours] "
                "[step_seconds] [threshold_km]"
            );
        }

        // 1. 입력 설정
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

        ClosestApproachRefiner refiner(
            config.timeTolerance
        );

        // 2. 위성 데이터 읽기
        const auto satellites =
            OMMParser::loadFromFile(inputPath);

        const auto& primary =
            findSatellite(satellites, primaryId);

        const auto& secondary =
            findSatellite(satellites, secondaryId);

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

        // 3. 설정 출력
        std::cout << "[CONFIGURATION]\n";

        std::cout << "Primary: "
                  << primary.name
                  << " (" << primaryId << ")\n";

        std::cout << "Secondary: "
                  << secondary.name
                  << " (" << secondaryId << ")\n";

        std::cout << "Start UTC: "
                  << TimeUtils::toISO8601(start)
                  << "\n";

        std::cout << "End UTC: "
                  << TimeUtils::toISO8601(end)
                  << "\n";

        std::cout << "Coarse Step: "
                  << config.stepSeconds
                  << " sec\n";

        std::cout << "Screening Threshold: "
                  << config.screeningThresholdKm
                  << " km\n";

        std::cout << "Time Tolerance: "
                  << config.timeTolerance
                  << " sec\n";

        std::cout << "Coordinate Frame: TEME\n";

        // 4. 상대 운동 계산 함수
        ClosestApproachRefiner::Evaluator evaluator =
            [&](const TimeUtils::TimePoint& time)
        {
            return RelativeMotionCalculator::evaluate(
                primaryPropagator,
                secondaryPropagator,
                time
            );
        };

        // 5. 기본 시간 샘플링
        const auto coarseStart =
            std::chrono::steady_clock::now();

        const auto coarseScan =
            detector.scan(
                primaryPropagator,
                secondaryPropagator,
                start,
                end
            );

        const auto coarseEnd =
            std::chrono::steady_clock::now();

        const double coarseTime =
            elapsedMilliseconds(
                coarseStart,
                coarseEnd
            );

        // 6. 삼분 탐색
        const auto ternary =
            runRefinement(
                coarseScan,
                refiner,
                evaluator,
                RefinementMethod::TernarySearch,
                primary.name,
                secondary.name
            );

        // 7. 이분법
        const auto bisection =
            runRefinement(
                coarseScan,
                refiner,
                evaluator,
                RefinementMethod::Bisection,
                primary.name,
                secondary.name
            );

        // 8. 1초 간격 비교용 완전 탐색
        auto referenceConfig = config;

        referenceConfig.stepSeconds = 1.0;

        ConjunctionDetector referenceDetector(
            referenceConfig
        );

        const auto referenceStart =
            std::chrono::steady_clock::now();

        const auto referenceScan =
            referenceDetector.scan(
                primaryPropagator,
                secondaryPropagator,
                start,
                end
            );

        const auto referenceEnd =
            std::chrono::steady_clock::now();

        const double referenceTime =
            elapsedMilliseconds(
                referenceStart,
                referenceEnd
            );

        // 9. 기본 샘플링 결과
        std::cout
            << "\n====================================\n"
            << "          COARSE SAMPLING\n"
            << "====================================\n";

        printMotion(coarseScan.getMinimum());

        std::cout << "Samples: "
                  << coarseScan.getSampleCount()
                  << "\n";

        std::cout << "SGP4 Evaluations: "
                  << coarseScan.getSampleCount() * 2
                  << "\n";

        std::cout << "Local Minimum Candidates: "
                  << coarseScan.localMinima.size()
                  << "\n";

        std::cout << "Screening Windows: "
                  << coarseScan.screeningWindows.size()
                  << "\n";

        std::cout << "Scan Time: "
                  << coarseTime
                  << " ms\n";

        // 10. 1초 간격 기준 결과
        std::cout
            << "\n====================================\n"
            << "       1-SECOND REFERENCE\n"
            << "====================================\n";

        printMotion(referenceScan.getMinimum());

        std::cout << "Samples: "
                  << referenceScan.getSampleCount()
                  << "\n";

        std::cout << "SGP4 Evaluations: "
                  << referenceScan.getSampleCount() * 2
                  << "\n";

        std::cout << "Scan Time: "
                  << referenceTime
                  << " ms\n";

        // 11. 정밀 탐색 결과 비교
        printBenchmark(
            "TERNARY REFINEMENT",
            ternary,
            coarseScan,
            coarseTime,
            referenceScan.getMinimum(),
            referenceTime
        );

        printBenchmark(
            "BISECTION REFINEMENT",
            bisection,
            coarseScan,
            coarseTime,
            referenceScan.getMinimum(),
            referenceTime
        );

        // 12. 정량적 결과 요약
        const double ternaryDistance =
            ternary.getBest()
                .event.getMissDistance().value();

        const double bisectionDistance =
            bisection.getBest()
                .event.getMissDistance().value();

        const auto ternaryCalls =
            (coarseScan.getSampleCount() +
             ternary.evaluations) * 2;

        const auto bisectionCalls =
            (coarseScan.getSampleCount() +
             bisection.evaluations) * 2;

        const auto referenceCalls =
            referenceScan.getSampleCount() * 2;

        std::cout
            << "\n====================================\n"
            << "         BENCHMARK SUMMARY\n"
            << "====================================\n";

        std::cout << "Method | Distance(km) | SGP4 Calls | Time(ms)\n";

        std::cout
            << "Coarse | "
            << coarseScan.getMinimum().distance
            << " | "
            << coarseScan.getSampleCount() * 2
            << " | "
            << coarseTime
            << "\n";

        std::cout
            << "Ternary | "
            << ternaryDistance
            << " | "
            << ternaryCalls
            << " | "
            << coarseTime + ternary.elapsedMilliseconds
            << "\n";

        std::cout
            << "Bisection | "
            << bisectionDistance
            << " | "
            << bisectionCalls
            << " | "
            << coarseTime + bisection.elapsedMilliseconds
            << "\n";

        std::cout
            << "Reference | "
            << referenceScan.getMinimum().distance
            << " | "
            << referenceCalls
            << " | "
            << referenceTime
            << "\n";

        std::cout
            << "\nDistance Difference Between Methods: "
            << std::abs(
                   ternaryDistance - bisectionDistance
               )
            << " km\n";

        // 13. 최소 거리 개선 검증
        const bool improvementValid =
            ternaryDistance <=
                coarseScan.getMinimum().distance + 1e-9 &&
            bisectionDistance <=
                coarseScan.getMinimum().distance + 1e-9;

        std::cout << "Improvement Validation: "
                  << (
                      improvementValid
                          ? "PASS"
                          : "FAIL"
                  )
                  << "\n";

        std::cout
            << "\nNOTE: The 1-second reference is "
            << "a sampled approximation, not ground truth.\n";

        std::cout
            << "Collision probability is not calculated.\n";

        return improvementValid &&
               ternary.unconvergedCount == 0 &&
               bisection.unconvergedCount == 0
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
