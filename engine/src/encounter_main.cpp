#include <iostream>
#include <iomanip>
#include <exception>
#include <stdexcept>
#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cmath>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"

#include "conjunction/RelativeMotionCalculator.hpp"
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/ClosestApproachRefiner.hpp"
#include "conjunction/EncounterAnalyzer.hpp"

using namespace orbit;

// NORAD ID 입력 검증
int parseNoradId(const std::string& text)
{
    std::size_t consumed = 0;

    const int id = std::stoi(
        text, &consumed
    );

    if (consumed != text.size() || id <= 0)
    {
        throw std::invalid_argument(
            "Invalid NORAD ID"
        );
    }

    return id;
}

// 양수 실수 입력 검증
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
                return satellite.noradId ==
                    noradId;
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

// 시간 측정 함수
double elapsedMilliseconds(
    const std::chrono::steady_clock::time_point& start,
    const std::chrono::steady_clock::time_point& end
)
{
    return std::chrono::duration<double, std::milli>(
        end - start
    ).count();
}

// RTN 벡터 출력
void printRTN(
    const Vector3& vector,
    const std::string& unit
)
{
    std::cout
        << "  Radial:     "
        << vector.getX() << " " << unit << "\n"
        << "  Transverse: "
        << vector.getY() << " " << unit << "\n"
        << "  Normal:     "
        << vector.getZ() << " " << unit << "\n";
}

// 근접 접근 이벤트 출력
void printEncounter(
    const ConjunctionCharacteristics& result,
    std::size_t index
)
{
    const auto& event = result.event;
    const auto& geometry = result.geometry;

    std::cout
        << "\n====================================\n"
        << "         ENCOUNTER #" << index << "\n"
        << "====================================\n";

    std::cout
        << "Primary: " << event.primaryName << "\n"
        << "Secondary: " << event.secondaryName << "\n";

    std::cout
        << "TCA UTC: "
        << TimeUtils::toISO8601(
               event.getTCA().value()
           )
        << "\n";

    std::cout
        << "Miss Distance: "
        << event.getMissDistance().value()
        << " km\n";

    std::cout
        << "Relative Speed: "
        << geometry.motion.relativeSpeed
        << " km/s\n";

    std::cout << "Range Rate: ";

    if (geometry.motion.rangeRate)
    {
        std::cout
            << *geometry.motion.rangeRate
            << " km/s\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << std::boolalpha;

    std::cout
        << "Minimum At Boundary: "
        << event.minimumAtBoundary
        << "\n";

    // 위성별 속도 및 접근 각도
    std::cout
        << "\n[VELOCITY CHARACTERISTICS]\n";

    std::cout
        << "Primary Speed: "
        << geometry.primarySpeed
        << " km/s\n";

    std::cout
        << "Secondary Speed: "
        << geometry.secondarySpeed
        << " km/s\n";

    std::cout << "Encounter Angle: ";

    if (geometry.encounterAngleDeg)
    {
        std::cout
            << *geometry.encounterAngleDeg
            << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    // RTN 위치
    std::cout
        << "\n[RELATIVE POSITION IN RTN]\n";

    printRTN(
        geometry.relativePositionRTN,
        "km"
    );

    // RTN 축으로 투영한 상대 속도
    std::cout
        << "\n[RELATIVE VELOCITY PROJECTED ON RTN]\n";

    printRTN(
        geometry.relativeVelocityRTN,
        "km/s"
    );

    // 좌표 변환 후 거리 보존 검사
    const double normDifference =
        std::abs(
            geometry.relativePositionRTN.magnitude() -
            geometry.motion.distance
        );

    std::cout
        << "Position Norm Difference: "
        << normDifference
        << " km\n";

    // 기준 거리 이내의 구간 출력
    if (result.interval)
    {
        const auto& interval =
            *result.interval;

        std::cout
            << "\n[ENCOUNTER INTERVAL]\n";

        std::cout
            << "Threshold: "
            << event.screeningThresholdKm
            << " km\n";

        std::cout
            << "Entry UTC: "
            << TimeUtils::toISO8601(
                   interval.entryTime
               )
            << "\n";

        std::cout
            << "Exit UTC: "
            << TimeUtils::toISO8601(
                   interval.exitTime
               )
            << "\n";

        std::cout
            << "Duration: "
            << interval.getDurationSeconds()
            << " sec\n";

        std::cout
            << "Clipped At Start: "
            << interval.clippedAtStart
            << "\n";

        std::cout
            << "Clipped At End: "
            << interval.clippedAtEnd
            << "\n";

        std::cout
            << "Entry Bracket Width: "
            << interval.entryUncertaintySeconds
            << " sec\n";

        std::cout
            << "Exit Bracket Width: "
            << interval.exitUncertaintySeconds
            << " sec\n";

        std::cout
            << "Boundary Evaluations: "
            << interval.evaluations
            << "\n";
    }
}

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        std::cout
            << "====================================\n"
            << "          ORBIT Lab v0.2.0\n"
            << "     Conjunction Characteristics\n"
            << "====================================\n\n";

        if (argc > 8 || argc == 3)
        {
            throw std::invalid_argument(
                "Usage: encounter_engine "
                "[omm_csv] "
                "[primary_id secondary_id] "
                "[start_utc] [duration_hours] "
                "[step_seconds] [threshold_km]"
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

        EncounterAnalyzer analyzer(
            config.timeTolerance
        );

        // --------------------------------
        // 2. 데이터 로딩 및 초기화
        // --------------------------------

        const auto satellites =
            OMMParser::loadFromFile(inputPath);

        const auto& primary =
            findSatellite(
                satellites, primaryId
            );

        const auto& secondary =
            findSatellite(
                satellites, secondaryId
            );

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

        std::cout
            << "[CONFIGURATION]\n"
            << "Input: " << inputPath << "\n"
            << "Primary: " << primary.name << "\n"
            << "Secondary: " << secondary.name << "\n"
            << "Start UTC: "
            << TimeUtils::toISO8601(start) << "\n"
            << "End UTC: "
            << TimeUtils::toISO8601(end) << "\n"
            << "Step: "
            << config.stepSeconds << " sec\n"
            << "Threshold: "
            << config.screeningThresholdKm << " km\n"
            << "Time Tolerance: "
            << config.timeTolerance << " sec\n"
            << "Refinement: Ternary Search\n"
            << "Coordinate Frame: TEME / RTN\n";

        // --------------------------------
        // 3. 상대 운동 계산 함수
        // --------------------------------

        ClosestApproachRefiner::Evaluator evaluator =
            [&](const TimeUtils::TimePoint& time)
        {
            return RelativeMotionCalculator::evaluate(
                primaryPropagator,
                secondaryPropagator,
                time
            );
        };

        // --------------------------------
        // 4. 기본 샘플링
        // --------------------------------

        const auto scanStart =
            std::chrono::steady_clock::now();

        const auto scan =
            detector.scan(
                primaryPropagator,
                secondaryPropagator,
                start,
                end
            );

        const auto scanEnd =
            std::chrono::steady_clock::now();

        // --------------------------------
        // 5. 지역 최솟값 정밀화
        // --------------------------------

        std::vector<RefinementResult> refinements;

        refinements.reserve(
            scan.localMinima.size()
        );

        std::size_t refinementEvaluations = 0;
        std::size_t unresolvedCount = 0;
        std::size_t outsideCount = 0;

        const auto refinementStart =
            std::chrono::steady_clock::now();

        for (const auto& candidate : scan.localMinima)
        {
            auto refinement =
                refiner.refine(
                    scan,
                    candidate,
                    evaluator,
                    RefinementMethod::TernarySearch
                );

            refinementEvaluations +=
                refinement.evaluations;

            if (!refinement.converged ||
                !refinement.event.refined)
            {
                ++unresolvedCount;
                continue;
            }

            if (!refinement.event.isWithinThreshold())
            {
                ++outsideCount;
                continue;
            }

            refinement.event.primaryName =
                primary.name;

            refinement.event.secondaryName =
                secondary.name;

            refinements.push_back(
                refinement
            );
        }

        const auto refinementEnd =
            std::chrono::steady_clock::now();

        // --------------------------------
        // 6. 근접 접근 특성 분석
        // --------------------------------

        std::vector<ConjunctionCharacteristics>
            encounters;

        encounters.reserve(
            refinements.size()
        );

        std::size_t boundaryEvaluations = 0;
        std::size_t geometryEvaluations = 0;

        const auto analysisStart =
            std::chrono::steady_clock::now();

        for (const auto& refinement : refinements)
        {
            const auto tca =
                refinement.event.getTCA().value();

            const auto primaryState =
                primaryPropagator.propagate(tca);

            const auto secondaryState =
                secondaryPropagator.propagate(tca);

            ++geometryEvaluations;

            const auto characteristics =
                analyzer.analyze(
                    scan,
                    refinement,
                    primaryState,
                    secondaryState,
                    evaluator
                );

            if (characteristics.interval)
            {
                boundaryEvaluations +=
                    characteristics.interval
                                   ->evaluations;
            }

            encounters.push_back(
                characteristics
            );
        }

        const auto analysisEnd =
            std::chrono::steady_clock::now();

        // --------------------------------
        // 7. 결과 출력 및 내부 검증
        // --------------------------------

        bool valid = true;

        for (std::size_t i = 0;
             i < encounters.size();
             ++i)
        {
            const auto& result = encounters[i];

            printEncounter(result, i + 1);

            const auto& geometry =
                result.geometry;

            const auto tca =
                result.event.getTCA().value();

            if (std::abs(
                    geometry.relativePositionRTN
                            .magnitude()
                    - geometry.motion.distance
                ) > 1e-7 ||
                std::abs(
                    geometry.relativeVelocityRTN
                            .magnitude()
                    - geometry.motion.relativeSpeed
                ) > 1e-7)
            {
                valid = false;
            }

            if (!result.interval)
            {
                valid = false;
                continue;
            }

            const auto& interval =
                result.interval.value();

            if (interval.entryTime < start ||
                interval.exitTime > end ||
                interval.entryTime > tca ||
                interval.exitTime < tca ||
                interval.getDurationSeconds() < 0.0 ||
                interval.entryUncertaintySeconds >
                    config.timeTolerance ||
                interval.exitUncertaintySeconds >
                    config.timeTolerance)
            {
                valid = false;
            }
        }

        // --------------------------------
        // 8. 최종 성능 통계
        // --------------------------------

        const double scanTime =
            elapsedMilliseconds(
                scanStart, scanEnd
            );

        const double refinementTime =
            elapsedMilliseconds(
                refinementStart,
                refinementEnd
            );

        const double analysisTime =
            elapsedMilliseconds(
                analysisStart,
                analysisEnd
            );

        const std::size_t totalPairEvaluations =
            scan.getSampleCount() +
            refinementEvaluations +
            geometryEvaluations +
            boundaryEvaluations;

        std::cout
            << "\n====================================\n"
            << "             SUMMARY\n"
            << "====================================\n";

        std::cout
            << "Coarse Samples: "
            << scan.getSampleCount() << "\n";

        std::cout
            << "Local Minimum Candidates: "
            << scan.localMinima.size() << "\n";

        std::cout
            << "Outside Threshold: "
            << outsideCount << "\n";

        std::cout
            << "Unresolved Candidates: "
            << unresolvedCount << "\n";

        std::cout
            << "Analyzed Encounters: "
            << encounters.size() << "\n";

        std::cout
            << "Refinement Pair Evaluations: "
            << refinementEvaluations << "\n";

        std::cout
            << "Geometry Pair Evaluations: "
            << geometryEvaluations << "\n";

        std::cout
            << "Boundary Pair Evaluations: "
            << boundaryEvaluations << "\n";

        std::cout
            << "Total SGP4 Evaluations: "
            << totalPairEvaluations * 2 << "\n";

        std::cout
            << "Coarse Scan Time: "
            << scanTime << " ms\n";

        std::cout
            << "Refinement Time: "
            << refinementTime << " ms\n";

        std::cout
            << "Characteristics Analysis Time: "
            << analysisTime << " ms\n";

        std::cout
            << "Combined Time: "
            << scanTime + refinementTime + analysisTime
            << " ms\n";

        std::cout
            << "Result Validation: "
            << (
                !valid
                    ? "FAIL"
                    : encounters.empty()
                        ? "NOT EXERCISED"
                        : "PASS"
               )
            << "\n";

        if (unresolvedCount > 0)
        {
            std::cout
                << "NOTICE: Some closest approach "
                << "candidates remain unresolved.\n";
        }

        if (encounters.empty())
        {
            std::cout
                << "No refined encounter analyzed "
                << "within threshold.\n";
        }

        std::cout
            << "\nNOTE: Distance-based screening only.\n"
            << "Intervals may overlap between minima.\n"
            << "Collision probability is not calculated.\n";

        return valid ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what()
                  << "\n";

        return 1;
    }
}