#include <iostream>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <exception>

#include "conjunction/ConjunctionBenchmark.hpp"
#include "conjunction/ConjunctionReportExporter.hpp"
#include "satellite/OMMParser.hpp"

using namespace orbit;

namespace
{
    // 테스트용 파일 읽기
    std::string read(
        const std::filesystem::path& p
    )
    {
        std::ifstream in(
            p,
            std::ios::binary
        );

        if (!in)
        {
            throw std::runtime_error(
                "Missing output file"
            );
        }

        return {
            std::istreambuf_iterator<char>(in),
            std::istreambuf_iterator<char>()
        };
    }

    // 테스트 종료 시 임시 파일 자동 삭제
    struct TempDirectory
    {
        std::filesystem::path path;

        ~TempDirectory()
        {
            std::error_code error;

            std::filesystem::remove_all(
                path,
                error
            );
        }
    };

    // 가상 근접 접근 결과 생성
    BenchmarkCase example(
        const TimeUtils::TimePoint& start
    )
    {
        BenchmarkCase item;

        auto& c = item.catalog;

        c.searchStart = start;

        c.searchEnd =
            start + std::chrono::seconds(100);

        c.config.search.screeningThresholdKm =
            100.0;

        RelativeMotion m;

        m.primaryNoradId = 10001;
        m.secondaryNoradId = 10002;

        m.timestamp =
            start + std::chrono::seconds(20);

        m.distance = 3.0;
        m.relativeSpeed = 2.0;

        ConjunctionCharacteristics e;

        e.event.primaryNoradId =
            m.primaryNoradId;

        e.event.secondaryNoradId =
            m.secondaryNoradId;

        // CSV 이스케이프 검증용 이름
        e.event.primaryName = "SAT, \"A\"";

        e.event.secondaryName = "SAT B";

        e.event.searchStart = c.searchStart;
        e.event.searchEnd = c.searchEnd;

        e.event.screeningThresholdKm = 100.0;

        e.event.refined = true;

        e.event.closestApproach = m;

        e.geometry.motion = m;

        e.geometry.relativePositionRTN =
            Vector3(3, 0, 0);

        e.geometry.relativeVelocityRTN =
            Vector3(0, 2, 0);

        EncounterInterval w;

        w.entryTime =
            start + std::chrono::seconds(10);

        w.exitTime =
            start + std::chrono::seconds(30);

        e.interval = w;

        c.encounters.push_back(e);

        PairConjunctionSummary p;

        p.primaryNoradId = 10001;
        p.secondaryNoradId = 10002;

        p.coarseMinimumDistanceKm = 4.0;

        p.samples = 4;

        p.localMinimumCandidates = 1;
        p.encounters = 1;

        c.pairs.push_back(p);

        c.statistics.totalSatellites = 2;
        c.statistics.totalPairs = 1;
        c.statistics.analyzedPairs = 1;
        c.statistics.analyzedEncounters = 1;
        c.statistics.localMinimumCandidates = 1;

        item.report =
            ConjunctionRiskClassifier()
                .generate(c);

        return item;
    }
}

int main()
{
    int passed = 0;
    int total = 0;

    auto check =
        [&](const std::string& name, bool success)
    {
        ++total;

        if (success)
        {
            ++passed;
        }

        std::cout
            << '[' << name << "] "
            << (success ? "PASS" : "FAIL")
            << '\n';
    };

    try
    {
        // --------------------------------
        // 1. 실행 시간 통계 검증
        // --------------------------------

        const auto timing =
            ConjunctionBenchmark::summarize({
                1, 2, 3, 4, 5
            });

        check(
            "TIMING STATISTICS",
            timing.meanMs == 3 &&
            timing.medianMs == 3 &&
            timing.minMs == 1 &&
            timing.maxMs == 5 &&
            std::abs(
                timing.sampleStdDevMs -
                std::sqrt(2.5)
            ) < 1e-12
        );

        // --------------------------------
        // 2. 짝수 개 중앙값 계산
        // --------------------------------

        check(
            "EVEN MEDIAN",
            ConjunctionBenchmark::summarize({
                1, 3
            }).medianMs == 2
        );

        // --------------------------------
        // 3. 잘못된 실행 시간 거부
        // --------------------------------

        bool rejected = false;

        try
        {
            ConjunctionBenchmark::summarize({
                std::numeric_limits<double>
                    ::quiet_NaN()
            });
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }

        check("INVALID TIMING", rejected);

        // 비교 테스트용 가상 데이터
        const auto start =
            TimeUtils::parseISO8601(
                "2026-11-27T00:00:00Z"
            );

        const auto a = example(start);

        auto b = a;

        // --------------------------------
        // 4. 완전히 동일한 결과 비교
        // --------------------------------

        check(
            "IDENTICAL RESULTS",
            ConjunctionBenchmark::compare(
                a, b, {0, 0, 0}
            ).matched == 3 &&
            ConjunctionBenchmark::compare(
                a, b, {0, 0, 0}
            ).agrees()
        );

        // --------------------------------
        // 5. 허용 오차 이내의 결과
        // --------------------------------

        b.catalog.encounters[0]
            .event.closestApproach->timestamp +=
                std::chrono::milliseconds(50);

        b.catalog.encounters[0]
            .event.closestApproach->distance += 0.01;

        b.report =
            ConjunctionRiskClassifier()
                .generate(b.catalog);

        check(
            "TOLERANCE MATCH",
            ConjunctionBenchmark::compare(
                a, b
            ).agrees() &&
            !ConjunctionBenchmark::compare(
                a, b, {0, 0, 0}
            ).agrees()
        );

        // --------------------------------
        // 6. 허용 오차를 초과한 TCA
        // --------------------------------

        b.catalog.encounters[0]
            .event.closestApproach->timestamp +=
                std::chrono::seconds(1);

        b.report =
            ConjunctionRiskClassifier()
                .generate(b.catalog);

        check(
            "TCA DIFFERENCE",
            ConjunctionBenchmark::compare(
                a, b
            ).different == 2
        );

        // --------------------------------
        // 7. 분류 플래그 불일치
        // --------------------------------

        b = a;

        b.report.entries[0]
            .requiresAssociationReview = true;

        check(
            "FLAG DIFFERENCE",
            ConjunctionBenchmark::compare(
                a, b
            ).different == 1
        );

        // --------------------------------
        // 8. 한쪽에만 존재하는 이벤트
        // --------------------------------

        b = a;

        b.catalog.encounters.clear();

        b.report =
            ConjunctionRiskClassifier()
                .generate(b.catalog);

        check(
            "UNMATCHED RECORDS",
            ConjunctionBenchmark::compare(
                a, b
            ).leftOnly == 2 &&
            ConjunctionBenchmark::compare(
                b, a
            ).rightOnly == 2
        );

        // --------------------------------
        // 9. 서로 다른 탐색 설정 거부
        // --------------------------------

        b = a;

        b.catalog.config.search.stepSeconds *= 2;

        rejected = false;

        try
        {
            ConjunctionBenchmark::compare(a, b);
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }

        check(
            "MIXED SETTINGS REJECTED",
            rejected
        );

        // --------------------------------
        // 테스트용 임시 폴더 생성
        // --------------------------------

        const auto path =
            std::filesystem::temp_directory_path() /
            (
                "orbit_step22_" +
                std::to_string(
                    std::chrono::steady_clock::now()
                        .time_since_epoch().count()
                )
            );

        if (!std::filesystem::create_directory(path))
        {
            throw std::runtime_error(
                "Temporary directory collision"
            );
        }

        TempDirectory temp{path};

        ConjunctionReportExporter::writeReports(
            path / "export",
            a.catalog,
            a.report
        );

        const auto raw =
            read(
                path /
                "export/conjunction_events.csv"
            );

        // --------------------------------
        // 10. CSV 문자열 이스케이프
        // --------------------------------

        check(
            "CSV QUOTING",
            raw.find(
                "\"SAT, \"\"A\"\"\""
            ) != std::string::npos
        );

        // --------------------------------
        // 11. CSV 및 JSON 파일 생성
        // --------------------------------

        check(
            "CSV AND JSON FILES",

            read(
                path / "export/screening_report.csv"
            ).find("source_count") !=
                std::string::npos &&

            read(
                path / "export/unresolved_candidates.csv"
            ).find("representative_sample_utc") !=
                std::string::npos &&

            read(
                path / "export/pair_summary.csv"
            ).find("10001,10002") !=
                std::string::npos &&

            read(
                path / "export/catalog_summary.json"
            ).find("\"raw_encounters\": 1") !=
                std::string::npos
        );

        // --------------------------------
        // 12. 잘못된 저장 결과 거부
        // --------------------------------

        b = a;

        b.report.statistics.rawEncounters = 99;

        rejected = false;

        try
        {
            ConjunctionReportExporter::writeReports(
                path / "bad",
                b.catalog,
                b.report
            );
        }
        catch (const std::invalid_argument&)
        {
            rejected = true;
        }

        check(
            "EXPORT MISMATCH REJECTED",
            rejected
        );

        // --------------------------------
        // 13. 실제 SGP4 반복 실행 검증
        // --------------------------------

        auto first =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            ).at(0);

        auto second = first;

        second.noradId =
            first.noradId + 1;

        second.name = "SYNTHETIC OFFSET";

        second.meanAnomaly =
            std::fmod(
                first.meanAnomaly + 1.0,
                360.0
            );

        const auto epoch =
            TimeUtils::parseISO8601(
                first.epoch
            );

        AllPairsConfig config;

        config.search.stepSeconds = 30.0;
        config.search.timeTolerance = 0.1;

        // 테스트의 근접 접근 분석을 위해
        // 의도적으로 큰 기준 거리 사용
        config.search.screeningThresholdKm =
            20000.0;

        const auto run =
            ConjunctionBenchmark::run(
                {first, second},
                epoch,
                epoch + std::chrono::seconds(600),
                config,
                {},
                2
            );

        check(
            "REPEATED SGP4 INTEGRATION",
            run.runs.size() == 4 &&
            run.reproducible &&
            run.reference[0]
                .catalog.statistics.analyzedPairs == 1 &&
            run.reference[1]
                .catalog.statistics.coarseEvaluations == 21 &&
            !run.reference[0].report.entries.empty()
        );

        // --------------------------------
        // 14. 알고리즘 교차 실행 순서
        // --------------------------------

        check(
            "ALTERNATING ORDER",
            run.runs[0].method ==
                RefinementMethod::TernarySearch &&
            run.runs[1].method ==
                RefinementMethod::Bisection &&
            run.runs[2].method ==
                RefinementMethod::Bisection &&
            run.runs[3].method ==
                RefinementMethod::TernarySearch
        );

        // --------------------------------
        // 15. 벤치마크 결과 저장
        // --------------------------------

        ConjunctionBenchmark::writeResults(
            path / "benchmark",
            run
        );

        check(
            "BENCHMARK EXPORT",

            read(
                path / "benchmark/benchmark_results.csv"
            ).find("repeat_agrees") !=
                std::string::npos &&

            read(
                path / "benchmark/benchmark_statistics.csv"
            ).find("sample_stddev_ms") !=
                std::string::npos &&

            read(
                path / "benchmark/comparisons.csv"
            ).find("abs_distance_delta_km") !=
                std::string::npos &&

            read(
                path / "benchmark/benchmark_summary.json"
            ).find("\"reproducible_core_fields\": true") !=
                std::string::npos &&

            std::filesystem::exists(
                path / "benchmark/ternary/catalog_summary.json"
            ) &&

            std::filesystem::exists(
                path / "benchmark/bisection/catalog_summary.json"
            )
        );

        std::cout
            << "\nPassed: "
            << passed << " / " << total
            << '\n';

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << '\n';

        return 1;
    }
}