#include <iostream>
#include <iomanip>
#include <filesystem>
#include <string>
#include <cmath>
#include <stdexcept>
#include <exception>

#include "conjunction/ConjunctionBenchmark.hpp"
#include "satellite/OMMParser.hpp"

using namespace orbit;

namespace
{
    // 양수 실수 입력 검증
    double positive(const std::string& text)
    {
        std::size_t used = 0;

        const double v =
            std::stod(text, &used);

        if (used != text.size() ||
            !std::isfinite(v) ||
            v <= 0)
        {
            throw std::invalid_argument(
                "Invalid positive number: " + text
            );
        }

        return v;
    }

    // 반복 측정 횟수 검증
    std::size_t repetitions(
        const std::string& text
    )
    {
        const double v = positive(text);

        if (v < 2 ||
            v > 100 ||
            std::floor(v) != v)
        {
            throw std::invalid_argument(
                "Repetitions must be an integer "
                "from 2 to 100"
            );
        }

        return static_cast<std::size_t>(v);
    }
}

int main(int argc, char* argv[])
{
    try
    {
        // --------------------------------
        // 1. 명령줄 인자 검사
        // --------------------------------

        if (argc < 4 || argc > 8)
        {
            throw std::invalid_argument(
                "Usage: benchmark_engine "
                "<omm_csv> <start_utc> <new_output_dir> "
                "[duration_hours] [step_seconds] "
                "[threshold_km] [repetitions]"
            );
        }

        const std::filesystem::path input =
            argv[1];

        const auto start =
            TimeUtils::parseISO8601(argv[2]);

        const std::filesystem::path output =
            argv[3];

        const double hours =
            argc >= 5
                ? positive(argv[4])
                : 24.0;

        if (hours > 168.0)
        {
            throw std::invalid_argument(
                "Search duration exceeds 168 hours"
            );
        }

        const auto end =
            TimeUtils::addMinutes(
                start,
                hours * 60.0
            );

        // --------------------------------
        // 2. 분석 설정
        // --------------------------------

        AllPairsConfig config;

        config.search.stepSeconds =
            argc >= 6
                ? positive(argv[5])
                : 30.0;

        config.search.screeningThresholdKm =
            argc >= 7
                ? positive(argv[6])
                : 100.0;

        config.search.timeTolerance = 0.1;

        config.maxSatellites = 100;

        const auto count =
            argc >= 8
                ? repetitions(argv[7])
                : std::size_t{5};

        ConjunctionRiskConfig risk;

        ComparisonTolerance tolerance;

        if (start >= end)
        {
            throw std::invalid_argument(
                "Empty search interval"
            );
        }

        // --------------------------------
        // 3. 입력 데이터 스냅샷 저장
        // --------------------------------

        if (!std::filesystem::is_regular_file(input))
        {
            throw std::runtime_error(
                "OMM input is not a regular file"
            );
        }

        // 이전 실험 결과 덮어쓰기 방지
        if (!std::filesystem::create_directories(output))
        {
            throw std::runtime_error(
                "Output directory already exists; "
                "choose a new directory"
            );
        }

        const auto snapshot =
            output / "input_omm.csv";

        std::filesystem::copy_file(
            input,
            snapshot
        );

        // 원본 경로가 아닌 복사본을 읽어 분석
        const auto satellites =
            OMMParser::loadFromFile(
                snapshot.string()
            );

        // --------------------------------
        // 4. 분석 설정 출력
        // --------------------------------

        std::cout
            << std::fixed
            << std::setprecision(8)

            << "ORBIT Lab - Phase 3 Benchmark\n"

            << "Start UTC: "
            << TimeUtils::toISO8601(start)
            << '\n'

            << "End UTC: "
            << TimeUtils::toISO8601(end)
            << '\n'

            << "Satellites: "
            << satellites.size()
            << '\n'

            << "Pairs: "
            << AllPairsAnalyzer::calculatePairCount(
                   satellites.size()
               )
            << '\n'

            << "Repetitions Per Method: "
            << count
            << '\n'

            << "Warmups Per Method: 1 (not recorded)\n"

            << "Coarse Step: "
            << config.search.stepSeconds
            << " sec\n"

            << "Threshold: "
            << config.search.screeningThresholdKm
            << " km\n";

        // --------------------------------
        // 5. 전체 반복 벤치마크 실행
        // --------------------------------

        const auto result =
            ConjunctionBenchmark::run(
                satellites,
                start,
                end,
                config,
                risk,
                count,
                tolerance
            );

        // --------------------------------
        // 6. 결과 파일 저장
        // --------------------------------

        ConjunctionBenchmark::writeResults(
            output,
            result
        );

        // --------------------------------
        // 7. 알고리즘별 통계 출력
        // --------------------------------

        std::cout
            << "\n[BENCHMARK STATISTICS]\n";

        for (std::size_t i = 0; i < 2; ++i)
        {
            const auto& s =
                result.timing[i];

            const auto& c =
                result.reference[i].catalog;

            const auto& r =
                result.reference[i].report;

            std::cout
                << (
                    i == 0
                        ? "Ternary Search"
                        : "Bisection (with fallback)"
                   )
                << '\n'

                << "  Mean: "
                << s.meanMs
                << " ms\n"

                << "  Median: "
                << s.medianMs
                << " ms\n"

                << "  Sample StdDev: "
                << s.sampleStdDevMs
                << " ms\n"

                << "  Min / Max: "
                << s.minMs << " / " << s.maxMs
                << " ms\n"

                << "  SGP4 Calls: "
                << c.statistics.getTotalSGP4Evaluations()
                << '\n'

                << "  Raw / Merged / Unresolved: "
                << r.statistics.rawEncounters
                << " / "
                << r.statistics.mergedEncounters
                << " / "
                << r.statistics.unresolvedCandidates
                << '\n';
        }

        // 평균 실행 시간 기반 속도 향상률
        if (result.timing[1].meanMs > 0.0)
        {
            std::cout
                << "Mean Speedup (Ternary / Bisection): "
                << result.timing[0].meanMs /
                   result.timing[1].meanMs
                << " x\n";
        }

        // --------------------------------
        // 8. 개별 결과 비교 요약
        // --------------------------------

        const auto& c =
            result.crossMethod;

        std::cout
            << "\n[COMPARISON SUMMARY]\n"

            << "Matched Records: "
            << c.matched
            << '\n'

            << "Different Records: "
            << c.different
            << '\n'

            << "Ternary Only: "
            << c.leftOnly
            << '\n'

            << "Bisection Only: "
            << c.rightOnly
            << '\n'

            << "Cross-Method Agreement: "
            << (
                c.agrees()
                    ? "PASS"
                    : "DIFFERENCES FOUND"
               )
            << '\n'

            << "Repeat Core Result Validation: "
            << (
                result.reproducible
                    ? "PASS"
                    : "FAIL"
               )
            << '\n'

            << "Export: SUCCESS\n"

            << "Output Directory: "
            << output.string()
            << '\n'

            << "NOTE: Distance-based model screening, "
            << "not collision probability.\n";

        // 서로 다른 알고리즘의 수치 차이는
        // 실험 결과로 보존
        return result.reproducible ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << '\n'

            << "If the output directory was created, "
            << "it may contain partial results.\n";

        return 1;
    }
}