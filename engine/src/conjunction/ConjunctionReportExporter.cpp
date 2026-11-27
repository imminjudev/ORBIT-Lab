#include "conjunction/ConjunctionReportExporter.hpp"
#include "conjunction/ConjunctionRiskClassifier.hpp"

#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <cmath>

namespace orbit
{
    namespace
    {
        // CSV 문자열 이스케이프 처리
        std::string csv(const std::string& s)
        {
            std::string result = "\"";

            for (char c : s)
            {
                if (c == '"')
                {
                    result += '"';
                }

                result += c;
            }

            return result + '"';
        }

        const char* boolean(bool value)
        {
            return value ? "true" : "false";
        }

        std::string utc(
            const TimeUtils::TimePoint& t
        )
        {
            return TimeUtils::toISO8601(t);
        }

        // 유효한 실수만 저장
        void number(
            std::ostream& out,
            double value
        )
        {
            if (!std::isfinite(value))
            {
                throw std::runtime_error(
                    "Non-finite export value"
                );
            }

            out << value;
        }

        // 공통 파일 저장 함수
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

        // 위성 쌍 정보 출력
        void pair(
            std::ostream& out,
            const ConjunctionEvent& e
        )
        {
            out << e.primaryNoradId << ','
                << e.secondaryNoradId << ','
                << csv(e.primaryName) << ','
                << csv(e.secondaryName);
        }

        // 상대 운동 정보 출력
        void motion(
            std::ostream& out,
            const RelativeMotion& m
        )
        {
            out << csv(utc(m.timestamp)) << ',';

            number(out, m.distance);
            out << ',';

            number(out, m.relativeSpeed);
            out << ',';

            if (m.rangeRate)
            {
                number(out, *m.rangeRate);
            }
        }

        // 근접 접근 시간 구간 출력
        void interval(
            std::ostream& out,
            const EncounterInterval& w
        )
        {
            out << csv(utc(w.entryTime)) << ','
                << csv(utc(w.exitTime)) << ',';

            number(out, w.getDurationSeconds());

            out << ','
                << boolean(w.clippedAtStart) << ','
                << boolean(w.clippedAtEnd) << ',';

            number(out, w.entryUncertaintySeconds);
            out << ',';

            number(out, w.exitUncertaintySeconds);
            out << ',' << w.evaluations;
        }

        // 3차원 벡터 출력
        void vector(
            std::ostream& out,
            const Vector3& v
        )
        {
            number(out, v.getX());
            out << ',';

            number(out, v.getY());
            out << ',';

            number(out, v.getZ());
        }

        // RTN 및 접근 각도 출력
        void geometry(
            std::ostream& out,
            const EncounterGeometry& g
        )
        {
            if (g.encounterAngleDeg)
            {
                number(out, *g.encounterAngleDeg);
            }

            out << ',';
            vector(out, g.relativePositionRTN);

            out << ',';
            vector(out, g.relativeVelocityRTN);
        }

        // CSV 공통 헤더
        constexpr const char* pairHeader =
            "primary_id,secondary_id,"
            "primary_name,secondary_name";

        constexpr const char* motionHeader =
            "tca_utc,miss_distance_km,"
            "relative_speed_km_s,range_rate_km_s";

        constexpr const char* intervalHeader =
            "entry_utc,exit_utc,duration_seconds,"
            "clipped_at_start,clipped_at_end,"
            "entry_bracket_seconds,exit_bracket_seconds,"
            "boundary_pair_evaluations";

        constexpr const char* geometryHeader =
            "encounter_angle_deg,"
            "rtn_r_km,rtn_t_km,rtn_n_km,"
            "rtn_vr_km_s,rtn_vt_km_s,rtn_vn_km_s";
    }

    void ConjunctionReportExporter::writeReports(
        const std::filesystem::path& directory,
        const CatalogConjunctionResult& catalog,
        const ConjunctionRiskReport& report
    )
    {
        // --------------------------------
        // 1. 입력 결과 일관성 검사
        // --------------------------------

        if (catalog.searchStart != report.searchStart ||
            catalog.searchEnd != report.searchEnd ||
            catalog.config.search.screeningThresholdKm !=
                report.screeningThresholdKm ||
            catalog.encounters.size() !=
                report.statistics.rawEncounters ||
            report.entries.size() !=
                report.statistics.mergedEncounters ||
            catalog.unresolved.size() !=
                report.unresolved.size() ||
            report.unresolved.size() !=
                report.statistics.unresolvedCandidates ||
            catalog.pairs.size() !=
                catalog.statistics.totalPairs)
        {
            throw std::invalid_argument(
                "Export catalog/report mismatch"
            );
        }

        std::filesystem::create_directories(
            directory
        );

        // --------------------------------
        // 2. 원본 근접 접근 이벤트 저장
        // --------------------------------

        writeFile(
            directory / "conjunction_events.csv",

            [&](std::ostream& out)
            {
                out << pairHeader << ','
                    << motionHeader << ','
                    << intervalHeader << ','
                    << geometryHeader
                    << ",minimum_at_boundary\r\n";

                for (const auto& e : catalog.encounters)
                {
                    pair(out, e.event);
                    out << ',';

                    motion(
                        out,
                        e.event.closestApproach.value()
                    );

                    out << ',';

                    interval(
                        out,
                        e.interval.value()
                    );

                    out << ',';

                    geometry(out, e.geometry);

                    out << ','
                        << boolean(
                               e.event.minimumAtBoundary
                           )
                        << "\r\n";
                }
            }
        );

        // --------------------------------
        // 3. 통합 및 분류 결과 저장
        // --------------------------------

        writeFile(
            directory / "screening_report.csv",

            [&](std::ostream& out)
            {
                out << "rank,"
                    << pairHeader << ','
                    << motionHeader << ','
                    << intervalHeader << ','
                    << geometryHeader
                    << ",minimum_at_boundary,"
                    << "distance_band,source_count,"
                    << "persistent_proximity,"
                    << "low_relative_motion,"
                    << "association_review\r\n";

                std::size_t rank = 0;

                for (const auto& e : report.entries)
                {
                    const auto& m = e.conjunction;

                    out << ++rank << ',';

                    pair(out, m.representative.event);
                    out << ',';

                    motion(
                        out,
                        m.representative.event
                            .closestApproach.value()
                    );

                    out << ',';

                    interval(out, m.interval);

                    out << ',';

                    geometry(
                        out,
                        m.representative.geometry
                    );

                    out << ','
                        << boolean(
                               m.representative.event
                                   .minimumAtBoundary
                           )
                        << ','
                        << csv(
                               ConjunctionRiskClassifier
                                   ::bandToString(e.band)
                           )
                        << ',' << m.sourceCount
                        << ','
                        << boolean(e.persistentProximity)
                        << ','
                        << boolean(e.lowRelativeMotion)
                        << ','
                        << boolean(
                               e.requiresAssociationReview
                           )
                        << "\r\n";
                }
            }
        );

        // --------------------------------
        // 4. 미해결 후보 저장
        // --------------------------------

        writeFile(
            directory / "unresolved_candidates.csv",

            [&](std::ostream& out)
            {
                out << pairHeader
                    << ",method,"
                    << "representative_sample_utc,"
                    << "sample_distance_km,"
                    << "final_bracket_seconds,"
                    << "converged,"
                    << "association_review\r\n";

                for (const auto& e : report.unresolved)
                {
                    pair(out, e.event);

                    out << ','
                        << csv(
                               ClosestApproachRefiner
                                   ::methodToString(e.method)
                           )
                        << ','
                        << csv(
                               utc(e.coarseMinimum.timestamp)
                           )
                        << ',';

                    number(
                        out,
                        e.coarseMinimum.distance
                    );

                    out << ',';

                    number(
                        out,
                        e.finalIntervalSeconds
                    );

                    out << ','
                        << boolean(e.converged)
                        << ",true\r\n";
                }
            }
        );

        // --------------------------------
        // 5. 위성 쌍별 통계 저장
        // --------------------------------

        writeFile(
            directory / "pair_summary.csv",

            [&](std::ostream& out)
            {
                out << "primary_id,secondary_id,"
                    << "coarse_minimum_distance_km,"
                    << "samples,local_minimum_candidates,"
                    << "outside_threshold,"
                    << "unresolved_candidates,"
                    << "encounters\r\n";

                for (const auto& p : catalog.pairs)
                {
                    out << p.primaryNoradId << ','
                        << p.secondaryNoradId << ',';

                    number(
                        out,
                        p.coarseMinimumDistanceKm
                    );

                    out << ',' << p.samples
                        << ',' << p.localMinimumCandidates
                        << ',' << p.outsideThreshold
                        << ',' << p.unresolvedCandidates
                        << ',' << p.encounters
                        << "\r\n";
                }
            }
        );

        // --------------------------------
        // 6. JSON 전체 분석 요약 저장
        // --------------------------------

        writeFile(
            directory / "catalog_summary.json",

            [&](std::ostream& out)
            {
                const auto& s = catalog.statistics;
                const auto& r = report.statistics;
                const auto& c = catalog.config.search;
                const auto& k = report.config;

                out << "{\n"
                    << "  \"schema_version\": 1,\n"
                    << "  \"input_snapshot\": "
                    << "\"../input_omm.csv\",\n"

                    << "  \"start_utc\": \""
                    << utc(catalog.searchStart)
                    << "\",\n"

                    << "  \"end_utc\": \""
                    << utc(catalog.searchEnd)
                    << "\",\n"

                    << "  \"method\": \""
                    << ClosestApproachRefiner
                           ::methodToString(
                               catalog.config.method
                           )
                    << "\",\n"

                    << "  \"step_seconds\": ";

                number(out, c.stepSeconds);

                out << ",\n"
                    << "  \"time_tolerance_seconds\": ";

                number(out, c.timeTolerance);

                out << ",\n"
                    << "  \"screening_threshold_km\": ";

                number(out, c.screeningThresholdKm);

                out << ",\n"
                    << "  \"distance_bands_km\": [";

                number(out, k.criticalKm);
                out << ',';

                number(out, k.highKm);
                out << ',';

                number(out, k.mediumKm);
                out << ',';

                number(out, k.lowKm);
                out << ',';

                number(out, k.watchKm);
                out << ']';

                out << ",\n"
                    << "  \"association_distance_km\": ";

                number(out, k.associationDistanceKm);

                out << ",\n"
                    << "  \"association_speed_km_s\": ";

                number(out, k.associationSpeedKmS);

                out << ",\n"
                    << "  \"satellites\": "
                    << s.totalSatellites

                    << ",\n  \"pairs\": "
                    << s.totalPairs

                    << ",\n  \"analyzed_pairs\": "
                    << s.analyzedPairs

                    << ",\n  \"local_minimum_candidates\": "
                    << s.localMinimumCandidates

                    << ",\n  \"outside_threshold\": "
                    << s.outsideThreshold

                    << ",\n  \"raw_encounters\": "
                    << r.rawEncounters

                    << ",\n  \"merged_encounters\": "
                    << r.mergedEncounters

                    << ",\n  \"merged_duplicates\": "
                    << r.mergedDuplicates

                    << ",\n  \"unresolved_candidates\": "
                    << r.unresolvedCandidates

                    << ",\n  \"persistent_proximity\": "
                    << r.persistentProximityCount

                    << ",\n  \"low_relative_motion\": "
                    << r.lowRelativeMotionCount

                    << ",\n  \"association_review\": "
                    << r.associationReviewCount

                    << ",\n  \"band_counts\": [";

                for (std::size_t i = 0;
                     i < r.bandCounts.size();
                     ++i)
                {
                    if (i)
                    {
                        out << ',';
                    }

                    out << r.bandCounts[i];
                }

                out << "],\n"

                    << "  \"coarse_pair_evaluations\": "
                    << s.coarseEvaluations

                    << ",\n  \"refinement_pair_evaluations\": "
                    << s.refinementEvaluations

                    << ",\n  \"geometry_pair_evaluations\": "
                    << s.geometryEvaluations

                    << ",\n  \"boundary_pair_evaluations\": "
                    << s.boundaryEvaluations

                    << ",\n  \"sgp4_evaluations\": "
                    << s.getTotalSGP4Evaluations()

                    << ",\n  \"analysis_time_ms\": ";

                number(out, s.totalTimeMs);

                out << ",\n"
                    << "  \"postprocessing_time_ms\": ";

                number(out, r.totalTimeMs);

                out << ",\n"
                    << "  \"collision_probability_calculated\": false"
                    << "\n}\n";
            }
        );
    }
}