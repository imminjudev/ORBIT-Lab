#include "conjunction/ConjunctionBenchmark.hpp"
#include "conjunction/ConjunctionReportExporter.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace orbit
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        using Key = std::tuple<std::string, int, int>;

        using Groups =
            std::map<Key, std::vector<ComparisonRecord>>;

        constexpr std::array<RefinementMethod, 2> methods{
            RefinementMethod::TernarySearch,
            RefinementMethod::Bisection
        };

        constexpr std::array<const char*, 2> names{
            "ternary",
            "bisection"
        };

        // 비교 허용 오차 검증
        void validateTolerance(
            const ComparisonTolerance& t
        )
        {
            for (double v : {
                    t.timeSeconds,
                    t.distanceKm,
                    t.speedKmS
                })
            {
                if (!std::isfinite(v) || v < 0)
                {
                    throw std::invalid_argument(
                        "Invalid comparison tolerance"
                    );
                }
            }
        }

        // 두 시각의 절대 차이
        double seconds(
            const TimeUtils::TimePoint& a,
            const TimeUtils::TimePoint& b
        )
        {
            return std::abs(
                std::chrono::duration<double>(
                    a - b
                ).count()
            );
        }

        // 비교용 상태 플래그 문자열 생성
        std::string flags(bool a, bool b, bool c)
        {
            return std::string(a ? "1" : "0")
                + (b ? "1" : "0")
                + (c ? "1" : "0");
        }

        // 정상적으로 정밀화된 이벤트 변환
        ComparisonRecord resolved(
            const ConjunctionCharacteristics& e,
            const EncounterInterval& w,
            const std::string& kind
        )
        {
            const auto& m =
                e.event.closestApproach.value();

            ComparisonRecord r;

            r.kind = kind;

            r.primaryId =
                e.event.primaryNoradId;

            r.secondaryId =
                e.event.secondaryNoradId;

            r.time = m.timestamp;
            r.entry = w.entryTime;
            r.exit = w.exitTime;

            r.distanceKm = m.distance;
            r.speedKmS = m.relativeSpeed;

            r.attributes =
                "boundary/start/end=" +
                flags(
                    e.event.minimumAtBoundary,
                    w.clippedAtStart,
                    w.clippedAtEnd
                );

            return r;
        }

        // --------------------------------
        // 비교 대상 데이터 그룹 생성
        // --------------------------------

        Groups collect(const BenchmarkCase& item)
        {
            Groups groups;

            auto add = [&](ComparisonRecord r)
            {
                if (!std::isfinite(r.distanceKm) ||
                    r.distanceKm < 0 ||
                    (r.speedKmS &&
                        (!std::isfinite(*r.speedKmS) ||
                         *r.speedKmS < 0)))
                {
                    throw std::invalid_argument(
                        "Invalid comparison record"
                    );
                }

                // 동일 입력 순서를 전제로
                // 기준 위성 방향을 유지
                Key key{
                    r.kind,
                    r.primaryId,
                    r.secondaryId
                };

                groups[key].push_back(
                    std::move(r)
                );
            };

            // 원본 근접 접근 후보
            for (const auto& e :
                 item.catalog.encounters)
            {
                add(
                    resolved(
                        e,
                        e.interval.value(),
                        "raw"
                    )
                );
            }

            // 통합된 근접 접근 구간
            for (const auto& e :
                 item.report.entries)
            {
                const auto& m = e.conjunction;

                auto r = resolved(
                    m.representative,
                    m.interval,
                    "merged"
                );

                r.attributes +=
                    ";band=" +
                    std::to_string(
                        static_cast<int>(e.band)
                    )
                    + ";sources=" +
                    std::to_string(m.sourceCount)
                    + ";persistent/low/review=" +
                    flags(
                        e.persistentProximity,
                        e.lowRelativeMotion,
                        e.requiresAssociationReview
                    );

                add(std::move(r));
            }

            // 미해결 후보
            for (const auto& e :
                 item.report.unresolved)
            {
                ComparisonRecord r;

                r.kind = "unresolved";

                r.primaryId =
                    e.event.primaryNoradId;

                r.secondaryId =
                    e.event.secondaryNoradId;

                r.time =
                    e.coarseMinimum.timestamp;

                r.distanceKm =
                    e.coarseMinimum.distance;

                r.attributes =
                    ClosestApproachRefiner
                        ::methodToString(e.method)
                    + std::string(
                        e.converged
                            ? ";converged"
                            : ";unconverged"
                    );

                add(std::move(r));
            }

            // 전체 위성 쌍별 통계
            for (const auto& p :
                 item.catalog.pairs)
            {
                ComparisonRecord r;

                r.kind = "pair_summary";

                r.primaryId =
                    p.primaryNoradId;

                r.secondaryId =
                    p.secondaryNoradId;

                r.distanceKm =
                    p.coarseMinimumDistanceKm;

                r.attributes =
                    "samples=" +
                    std::to_string(p.samples)
                    + ";minima=" +
                    std::to_string(
                        p.localMinimumCandidates
                    )
                    + ";outside=" +
                    std::to_string(p.outsideThreshold)
                    + ";unresolved=" +
                    std::to_string(
                        p.unresolvedCandidates
                    )
                    + ";encounters=" +
                    std::to_string(p.encounters);

                add(std::move(r));
            }

            // 각 그룹 내부를 시간순으로 정렬
            for (auto& [key, records] : groups)
            {
                (void)key;

                std::sort(
                    records.begin(),
                    records.end(),

                    [](const auto& a, const auto& b)
                    {
                        // 통합 구간: 진입 시각 우선
                        // 원본 후보: TCA 우선
                        const auto ta =
                            a.kind == "merged"
                                ? a.entry
                                : a.time;

                        const auto tb =
                            b.kind == "merged"
                                ? b.entry
                                : b.time;

                        return std::tie(
                            ta,
                            a.time,
                            a.exit,
                            a.distanceKm,
                            a.speedKmS,
                            a.attributes
                        ) < std::tie(
                            tb,
                            b.time,
                            b.exit,
                            b.distanceKm,
                            b.speedKmS,
                            b.attributes
                        );
                    }
                );
            }

            return groups;
        }

        // 선택적 시간 데이터 비교
        bool closeTime(
            const std::optional<TimeUtils::TimePoint>& a,
            const std::optional<TimeUtils::TimePoint>& b,
            double t
        )
        {
            return a.has_value() == b.has_value()
                && (!a || seconds(*a, *b) <= t);
        }

        // 선택적 속도 데이터 비교
        bool closeSpeed(
            const std::optional<double>& a,
            const std::optional<double>& b,
            double t
        )
        {
            return a.has_value() == b.has_value()
                && (!a || std::abs(*a - *b) <= t);
        }

        // 허용 오차 기준 일치 여부
        bool agrees(
            const ComparisonRecord& a,
            const ComparisonRecord& b,
            const ComparisonTolerance& t
        )
        {
            return closeTime(
                       a.time, b.time, t.timeSeconds
                   )
                && closeTime(
                       a.entry, b.entry, t.timeSeconds
                   )
                && closeTime(
                       a.exit, b.exit, t.timeSeconds
                   )
                && std::abs(
                       a.distanceKm - b.distanceKm
                   ) <= t.distanceKm
                && closeSpeed(
                       a.speedKmS,
                       b.speedKmS,
                       t.speedKmS
                   )
                && a.attributes == b.attributes;
        }

        // CSV 문자열 처리
        std::string csv(const std::string& s)
        {
            std::string out = "\"";

            for (char c : s)
            {
                if (c == '"')
                {
                    out += '"';
                }

                out += c;
            }

            return out + '"';
        }

        // 파일 저장
        template<class Writer>
        void writeFile(
            const std::filesystem::path& path,
            Writer writer
        )
        {
            std::ofstream out(
                path,
                std::ios::binary | std::ios::trunc
            );

            out.imbue(std::locale::classic());

            out << std::setprecision(
                std::numeric_limits<double>::max_digits10
            );

            if (!out)
            {
                throw std::runtime_error(
                    "Cannot open " + path.string()
                );
            }

            writer(out);

            out.close();

            if (!out)
            {
                throw std::runtime_error(
                    "Cannot write " + path.string()
                );
            }
        }

        void optionalTime(
            std::ostream& out,
            const std::optional<TimeUtils::TimePoint>& time
        )
        {
            if (time)
            {
                out << csv(
                    TimeUtils::toISO8601(*time)
                );
            }
        }

        // 비교 레코드의 공통 필드 저장
        void recordFields(
            std::ostream& out,
            const std::optional<ComparisonRecord>& r
        )
        {
            if (!r)
            {
                // 비어 있는 6개 열
                out << ",,,,,";
                return;
            }

            optionalTime(out, r->time);
            out << ',';

            optionalTime(out, r->entry);
            out << ',';

            optionalTime(out, r->exit);

            out << ',' << r->distanceKm << ',';

            if (r->speedKmS)
            {
                out << *r->speedKmS;
            }

            out << ',' << csv(r->attributes);
        }
    }

    // --------------------------------
    // 1. 실행 시간 통계 계산
    // --------------------------------

    TimingStatistics ConjunctionBenchmark::summarize(
        const std::vector<double>& milliseconds
    )
    {
        if (milliseconds.empty())
        {
            throw std::invalid_argument(
                "No timing samples"
            );
        }

        auto sorted = milliseconds;

        for (double value : sorted)
        {
            if (!std::isfinite(value) || value < 0)
            {
                throw std::invalid_argument(
                    "Invalid timing sample"
                );
            }
        }

        std::sort(
            sorted.begin(),
            sorted.end()
        );

        const auto n = sorted.size();

        TimingStatistics r;

        r.minMs = sorted.front();
        r.maxMs = sorted.back();

        // 평균
        r.meanMs =
            std::accumulate(
                sorted.begin(),
                sorted.end(),
                0.0
            ) / static_cast<double>(n);

        // 중앙값
        r.medianMs =
            n % 2
                ? sorted[n / 2]
                : sorted[n / 2 - 1] / 2.0
                    + sorted[n / 2] / 2.0;

        // 표본 표준편차
        double sum = 0;

        for (double value : sorted)
        {
            sum +=
                (value - r.meanMs) *
                (value - r.meanMs);
        }

        r.sampleStdDevMs =
            n > 1
                ? std::sqrt(
                    sum / static_cast<double>(n - 1)
                  )
                : 0.0;

        return r;
    }

    // --------------------------------
    // 2. 알고리즘 개별 결과 비교
    // --------------------------------

    ComparisonResult ConjunctionBenchmark::compare(
        const BenchmarkCase& left,
        const BenchmarkCase& right,
        const ComparisonTolerance& tolerance
    )
    {
        validateTolerance(tolerance);

        if (left.catalog.searchStart !=
                right.catalog.searchStart ||
            left.catalog.searchEnd !=
                right.catalog.searchEnd ||
            left.catalog.config.search.stepSeconds !=
                right.catalog.config.search.stepSeconds ||
            left.catalog.config.search.timeTolerance !=
                right.catalog.config.search.timeTolerance ||
            left.catalog.config.search.screeningThresholdKm !=
                right.catalog.config.search.screeningThresholdKm)
        {
            throw std::invalid_argument(
                "Cannot compare different search settings"
            );
        }

        const auto a = collect(left);
        const auto b = collect(right);

        // 모든 비교 그룹의 합집합
        std::set<Key> keys;

        for (const auto& item : a)
        {
            keys.insert(item.first);
        }

        for (const auto& item : b)
        {
            keys.insert(item.first);
        }

        const std::vector<ComparisonRecord> empty;

        ComparisonResult result;

        for (const auto& key : keys)
        {
            const auto ai = a.find(key);
            const auto bi = b.find(key);

            const auto& av =
                ai == a.end()
                    ? empty
                    : ai->second;

            const auto& bv =
                bi == b.end()
                    ? empty
                    : bi->second;

            // 같은 위성 쌍 안에서 일대일 비교
            for (std::size_t i = 0;
                 i < std::max(av.size(), bv.size());
                 ++i)
            {
                ComparisonRow row;

                if (i < av.size())
                {
                    row.left = av[i];
                }

                if (i < bv.size())
                {
                    row.right = bv[i];
                }

                if (!row.left)
                {
                    row.status = "RIGHT_ONLY";
                    ++result.rightOnly;
                }
                else if (!row.right)
                {
                    row.status = "LEFT_ONLY";
                    ++result.leftOnly;
                }
                else if (
                    agrees(
                        *row.left,
                        *row.right,
                        tolerance
                    )
                )
                {
                    row.status = "MATCH";
                    ++result.matched;
                }
                else
                {
                    row.status = "DIFFERENT";
                    ++result.different;
                }

                result.rows.push_back(
                    std::move(row)
                );
            }
        }

        return result;
    }

    // --------------------------------
    // 3. 반복 벤치마크 실행
    // --------------------------------

    ConjunctionBenchmarkResult ConjunctionBenchmark::run(
        const std::vector<OMM>& satellites,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end,
        const AllPairsConfig& config,
        const ConjunctionRiskConfig& riskConfig,
        std::size_t repetitions,
        const ComparisonTolerance& tolerance
    )
    {
        validateTolerance(tolerance);

        if (repetitions < 2 ||
            repetitions > 100 ||
            satellites.size() < 2)
        {
            throw std::invalid_argument(
                "Require 2-100 repetitions "
                "and at least 2 satellites"
            );
        }

        ConjunctionBenchmarkResult result;

        result.tolerance = tolerance;

        std::array<std::vector<double>, 2> samples;

        // 하나의 전체 분석 실행
        auto execute =
            [&](std::size_t index, BenchmarkRun& run)
        {
            auto settings = config;

            settings.method = methods[index];

            AllPairsAnalyzer analyzer(settings);

            ConjunctionRiskClassifier classifier(
                riskConfig
            );

            // 성능 측정 시작
            const auto begin = Clock::now();

            BenchmarkCase item;

            item.catalog =
                analyzer.analyze(
                    satellites,
                    start,
                    end
                );

            item.report =
                classifier.generate(
                    item.catalog
                );

            // 성능 측정 종료
            run.totalMs =
                std::chrono::duration<double, std::milli>(
                    Clock::now() - begin
                ).count();

            run.method = methods[index];

            run.analysisMs =
                item.catalog.statistics.totalTimeMs;

            run.postprocessingMs =
                item.report.statistics.totalTimeMs;

            run.sgp4Calls =
                item.catalog.statistics
                    .getTotalSGP4Evaluations();

            run.raw =
                item.catalog.encounters.size();

            run.merged =
                item.report.entries.size();

            run.unresolved =
                item.report.unresolved.size();

            return item;
        };

        // --------------------------------
        // 3-A. 워밍업
        // --------------------------------

        for (std::size_t i = 0; i < 2; ++i)
        {
            BenchmarkRun warmup;

            (void)execute(i, warmup);
        }

        // --------------------------------
        // 3-B. 반복 성능 측정
        // --------------------------------

        for (std::size_t repetition = 0;
             repetition < repetitions;
             ++repetition)
        {
            for (std::size_t position = 0;
                 position < 2;
                 ++position)
            {
                // 알고리즘 실행 순서를 번갈아 변경
                const std::size_t index =
                    (position + repetition) % 2;

                BenchmarkRun run;

                run.repetition = repetition + 1;

                run.executionOrder =
                    result.runs.size() + 1;

                auto item = execute(index, run);

                if (repetition == 0)
                {
                    // 첫 번째 실행 결과를 기준으로 저장
                    result.reference[index] =
                        std::move(item);
                }
                else
                {
                    // 같은 알고리즘은 주요 수치가
                    // 정확하게 일치해야 함
                    const auto check =
                        compare(
                            result.reference[index],
                            item,
                            {0.0, 0.0, 0.0}
                        );

                    const auto& initial =
                        result.reference[index]
                            .catalog.statistics;

                    run.repeatAgrees =
                        check.agrees() &&
                        run.sgp4Calls ==
                            initial.getTotalSGP4Evaluations();

                    result.reproducible =
                        result.reproducible &&
                        run.repeatAgrees;
                }

                samples[index].push_back(
                    run.totalMs
                );

                result.runs.push_back(run);
            }
        }

        // --------------------------------
        // 3-C. 실행 시간 통계 생성
        // --------------------------------

        for (std::size_t i = 0; i < 2; ++i)
        {
            result.timing[i] =
                summarize(samples[i]);
        }

        // --------------------------------
        // 3-D. 두 알고리즘 간 결과 비교
        // --------------------------------

        result.crossMethod =
            compare(
                result.reference[0],
                result.reference[1],
                tolerance
            );

        return result;
    }

    // --------------------------------
    // 4. 최종 벤치마크 결과 저장
    // --------------------------------

    void ConjunctionBenchmark::writeResults(
        const std::filesystem::path& directory,
        const ConjunctionBenchmarkResult& result
    )
    {
        std::filesystem::create_directories(
            directory
        );

        // 알고리즘별 분석 결과 저장
        for (std::size_t i = 0; i < 2; ++i)
        {
            ConjunctionReportExporter::writeReports(
                directory / names[i],
                result.reference[i].catalog,
                result.reference[i].report
            );
        }

        // --------------------------------
        // 4-A. 개별 반복 실행 결과
        // --------------------------------

        writeFile(
            directory / "benchmark_results.csv",

            [&](std::ostream& out)
            {
                out << "method,repetition,"
                    << "execution_order,"
                    << "analysis_ms,postprocessing_ms,"
                    << "total_ms,sgp4_calls,"
                    << "raw,merged,unresolved,"
                    << "repeat_agrees\r\n";

                for (const auto& r : result.runs)
                {
                    out << csv(
                               ClosestApproachRefiner
                                   ::methodToString(r.method)
                           )
                        << ',' << r.repetition
                        << ',' << r.executionOrder
                        << ',' << r.analysisMs
                        << ',' << r.postprocessingMs
                        << ',' << r.totalMs
                        << ',' << r.sgp4Calls
                        << ',' << r.raw
                        << ',' << r.merged
                        << ',' << r.unresolved
                        << ','
                        << (
                            r.repeatAgrees
                                ? "true"
                                : "false"
                           )
                        << "\r\n";
                }
            }
        );

        // --------------------------------
        // 4-B. 실행 시간 통계
        // --------------------------------

        writeFile(
            directory / "benchmark_statistics.csv",

            [&](std::ostream& out)
            {
                out << "method,repetitions,"
                    << "mean_ms,median_ms,"
                    << "sample_stddev_ms,"
                    << "min_ms,max_ms\r\n";

                for (std::size_t i = 0; i < 2; ++i)
                {
                    const auto& s =
                        result.timing[i];

                    out << names[i]
                        << ',' << result.runs.size() / 2
                        << ',' << s.meanMs
                        << ',' << s.medianMs
                        << ',' << s.sampleStdDevMs
                        << ',' << s.minMs
                        << ',' << s.maxMs
                        << "\r\n";
                }
            }
        );

        // --------------------------------
        // 4-C. 개별 이벤트 비교 결과
        // --------------------------------

        writeFile(
            directory / "comparisons.csv",

            [&](std::ostream& out)
            {
                out << "kind,primary_id,secondary_id,"
                    << "status,ternary_time_utc,"
                    << "ternary_entry_utc,"
                    << "ternary_exit_utc,"
                    << "ternary_distance_km,"
                    << "ternary_speed_km_s,"
                    << "ternary_attributes,"
                    << "bisection_time_utc,"
                    << "bisection_entry_utc,"
                    << "bisection_exit_utc,"
                    << "bisection_distance_km,"
                    << "bisection_speed_km_s,"
                    << "bisection_attributes,"
                    << "abs_time_delta_seconds,"
                    << "abs_distance_delta_km,"
                    << "abs_speed_delta_km_s,"
                    << "abs_entry_delta_seconds,"
                    << "abs_exit_delta_seconds\r\n";

                for (const auto& row :
                     result.crossMethod.rows)
                {
                    const auto& k =
                        row.left
                            ? *row.left
                            : row.right.value();

                    out << k.kind
                        << ',' << k.primaryId
                        << ',' << k.secondaryId
                        << ',' << row.status
                        << ',';

                    recordFields(out, row.left);

                    out << ',';

                    recordFields(out, row.right);

                    out << ',';

                    if (row.left && row.right)
                    {
                        const auto& a = *row.left;
                        const auto& b = *row.right;

                        // TCA 또는 대표 샘플 시각 차이
                        if (a.time && b.time)
                        {
                            out << seconds(
                                *a.time,
                                *b.time
                            );
                        }

                        // 거리 차이
                        out << ','
                            << std::abs(
                                   a.distanceKm -
                                   b.distanceKm
                               )
                            << ',';

                        // 상대 속도 차이
                        if (a.speedKmS && b.speedKmS)
                        {
                            out << std::abs(
                                *a.speedKmS -
                                *b.speedKmS
                            );
                        }

                        // 진입 시각 차이
                        out << ',';

                        if (a.entry && b.entry)
                        {
                            out << seconds(
                                *a.entry,
                                *b.entry
                            );
                        }

                        // 이탈 시각 차이
                        out << ',';

                        if (a.exit && b.exit)
                        {
                            out << seconds(
                                *a.exit,
                                *b.exit
                            );
                        }
                    }
                    else
                    {
                        out << ",,,,";
                    }

                    out << "\r\n";
                }
            }
        );

        // --------------------------------
        // 4-D. 최종 비교 요약 JSON
        // --------------------------------

        writeFile(
            directory / "benchmark_summary.json",

            [&](std::ostream& out)
            {
                const auto& c =
                    result.crossMethod;

                out << "{\n"
                    << "  \"schema_version\": 1,\n"

                    << "  \"repetitions_per_method\": "
                    << result.runs.size() / 2

                    << ",\n  \"warmups_per_method\": 1"

                    << ",\n  \"time_tolerance_seconds\": "
                    << result.tolerance.timeSeconds

                    << ",\n  \"distance_tolerance_km\": "
                    << result.tolerance.distanceKm

                    << ",\n  \"speed_tolerance_km_s\": "
                    << result.tolerance.speedKmS

                    << ",\n  \"matched_records\": "
                    << c.matched

                    << ",\n  \"different_records\": "
                    << c.different

                    << ",\n  \"ternary_only_records\": "
                    << c.leftOnly

                    << ",\n  \"bisection_only_records\": "
                    << c.rightOnly

                    << ",\n  \"reproducible_core_fields\": "
                    << (
                        result.reproducible
                            ? "true"
                            : "false"
                       )

                    << "\n}\n";
            }
        );
    }
}