#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "conjunction/AllPairsAnalyzer.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

namespace orbit
{
    // 실행 시간 통계
    struct TimingStatistics
    {
        double meanMs{};
        double medianMs{};
        double sampleStdDevMs{};
        double minMs{};
        double maxMs{};
    };

    // 알고리즘 비교 허용 오차
    struct ComparisonTolerance
    {
        double timeSeconds{0.2};
        double distanceKm{0.05};
        double speedKmS{0.001};
    };

    // 원본 후보, 통합 구간, 미해결 후보,
    // 위성 쌍별 요약에 공통으로 사용하는 구조체
    struct ComparisonRecord
    {
        std::string kind;

        int primaryId{};
        int secondaryId{};

        // 미해결 후보에서는 TCA가 아닌 대표 샘플 시각
        std::optional<TimeUtils::TimePoint> time;
        std::optional<TimeUtils::TimePoint> entry;
        std::optional<TimeUtils::TimePoint> exit;

        double distanceKm{};

        std::optional<double> speedKmS;

        std::string attributes;
    };

    // 두 알고리즘의 개별 결과 비교
    struct ComparisonRow
    {
        std::optional<ComparisonRecord> left;
        std::optional<ComparisonRecord> right;

        std::string status;
    };

    // 전체 비교 결과
    struct ComparisonResult
    {
        std::vector<ComparisonRow> rows;

        std::size_t matched{};
        std::size_t different{};
        std::size_t leftOnly{};
        std::size_t rightOnly{};

        bool agrees() const
        {
            return different == 0 &&
                   leftOnly == 0 &&
                   rightOnly == 0;
        }
    };

    // 개별 벤치마크 실행 결과
    struct BenchmarkRun
    {
        RefinementMethod method{
            RefinementMethod::TernarySearch
        };

        std::size_t repetition{};
        std::size_t executionOrder{};

        double analysisMs{};
        double postprocessingMs{};
        double totalMs{};

        std::uint64_t sgp4Calls{};

        std::size_t raw{};
        std::size_t merged{};
        std::size_t unresolved{};

        bool repeatAgrees{true};
    };

    // 한 번의 전체 분석 결과
    struct BenchmarkCase
    {
        CatalogConjunctionResult catalog;

        ConjunctionRiskReport report;
    };

    // 최종 벤치마크 결과
    struct ConjunctionBenchmarkResult
    {
        // 0: Ternary Search
        // 1: Bisection (fallback 포함)
        std::array<BenchmarkCase, 2> reference;

        std::array<TimingStatistics, 2> timing;

        std::vector<BenchmarkRun> runs;

        ComparisonTolerance tolerance;

        ComparisonResult crossMethod;

        bool reproducible{true};
    };

    class ConjunctionBenchmark
    {
    public:
        // 실행 시간 통계 계산
        static TimingStatistics summarize(
            const std::vector<double>& milliseconds
        );

        // 개별 결과 비교
        static ComparisonResult compare(
            const BenchmarkCase& left,
            const BenchmarkCase& right,
            const ComparisonTolerance& tolerance = {}
        );

        // 전체 반복 벤치마크
        static ConjunctionBenchmarkResult run(
            const std::vector<OMM>& satellites,
            const TimeUtils::TimePoint& start,
            const TimeUtils::TimePoint& end,
            const AllPairsConfig& config,
            const ConjunctionRiskConfig& riskConfig,
            std::size_t repetitions = 5,
            const ComparisonTolerance& tolerance = {}
        );

        // 최종 결과 파일 저장
        static void writeResults(
            const std::filesystem::path& directory,
            const ConjunctionBenchmarkResult& result
        );
    };
}