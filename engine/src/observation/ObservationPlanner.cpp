
#include "observation/ObservationPlanner.hpp"

#include "propagation/SGP4Propagator.hpp"

#include "astronomy/SolarPositionCalculator.hpp"
#include "astronomy/EclipseCalculator.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <iomanip>
#include <string>
#include <sstream>
#include <locale>
#include <unordered_set>
#include <utility>

namespace orbit
{
    namespace
    {
        // 0 ~ 1 범위 정규화
        double clamp01(double value)
        {
            return std::clamp(
                value,
                0.0,
                1.0
            );
        }

        // CSV 문자열 이스케이프
        std::string escapeCSV(
            const std::string& value
        )
        {
            std::string result = "\"";

            for (char character : value)
            {
                if (character == '"')
                {
                    result += "\"\"";
                }
                else
                {
                    result += character;
                }
            }

            result += "\"";

            return result;
        }
    }

    // 생성자
    ObservationPlanner::ObservationPlanner(
        const PassSearchConfig& passConfig,
        const OpticalVisibilityConfig&
            opticalConfig
    )
        : passPredictor_(passConfig),
          opticalAnalyzer_(opticalConfig)
    {
        // 광학 분석 범위가 위성 통과 탐색
        // 범위를 벗어나지 않도록 검증
        if (opticalConfig.minElevation <
            passConfig.minElevation)
        {
            throw std::invalid_argument(
                "Optical elevation threshold is "
                "below geometric pass threshold"
            );
        }
    }

    // 관측 우선순위 점수 계산
    ObservationScore
    ObservationPlanner::calculateScore(
        const OpticalObservationWindow& window
    )
    {
        const auto& best =
            window.bestObservation;

        const double elevation =
            best.satelliteObservation.elevation;

        const double duration =
            window.getDurationSeconds();

        const double illumination =
            best.eclipseState.illuminationFraction;

        const double solarElevation =
            best.solarObservation.elevation;

        const double range =
            best.satelliteObservation.range;

        // 입력 데이터 검증
        if (!best.isVisible() ||
            !std::isfinite(elevation) ||
            !std::isfinite(duration) ||
            !std::isfinite(illumination) ||
            !std::isfinite(solarElevation) ||
            !std::isfinite(range) ||
            elevation < 0.0 ||
            elevation > 90.0 ||
            duration <= 0.0 ||
            illumination < 0.0 ||
            illumination > 1.0 ||
            solarElevation < -90.0 ||
            solarElevation > 90.0 ||
            range <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid observation score input"
            );
        }

        // 각 평가 요소의 기준값
        constexpr double MAX_ELEVATION = 90.0;

        constexpr double TARGET_DURATION = 600.0;

        constexpr double DARKNESS_REFERENCE = 18.0;

        constexpr double TARGET_RANGE = 400.0;

        ObservationScore score;

        // 1. 고도각 (35점)
        score.elevationScore =
            35.0 * clamp01(
                elevation / MAX_ELEVATION
            );

        // 2. 관측 지속 시간 (25점)
        score.durationScore =
            25.0 * clamp01(
                duration / TARGET_DURATION
            );

        // 3. 위성 조명 비율 (20점)
        score.illuminationScore =
            20.0 * clamp01(
                illumination
            );

        // 4. 관측자 주변 어두움 (10점)
        score.darknessScore =
            10.0 * clamp01(
                -solarElevation
                / DARKNESS_REFERENCE
            );

        // 5. 관측 거리 (10점)
        score.rangeScore =
            10.0 * clamp01(
                TARGET_RANGE / range
            );

        return score;
    }

    // 점수순 정렬 및 순위 부여
    void ObservationPlanner::rankEntries(
        std::vector<ObservationPlanEntry>& entries
    )
    {
        // 정렬에 사용되는 값의 유효성 검증
        for (const auto& entry : entries)
        {
            if (!std::isfinite(
                    entry.score.getTotalScore()
                ))
            {
                throw std::invalid_argument(
                    "Non-finite observation score"
                );
            }
        }

        // 점수 내림차순
        std::stable_sort(
            entries.begin(),
            entries.end(),

            [](const ObservationPlanEntry& left,
               const ObservationPlanEntry& right)
            {
                const double leftScore =
                    left.score.getTotalScore();

                const double rightScore =
                    right.score.getTotalScore();

                // 1. 점수가 높은 순서
                if (leftScore != rightScore)
                {
                    return leftScore > rightScore;
                }

                // 2. 점수가 같으면 시작 시각순
                if (left.window.start.timestamp !=
                    right.window.start.timestamp)
                {
                    return left.window.start.timestamp
                        < right.window.start.timestamp;
                }

                // 3. NORAD ID 오름차순
                return left.window.noradId
                    < right.window.noradId;
            }
        );

        // 순위 부여
        for (std::size_t i = 0;
             i < entries.size();
             ++i)
        {
            entries[i].rank = i + 1;
        }
    }

    // 여러 위성의 관측 계획 생성
    ObservationPlan ObservationPlanner::generate(
        const std::vector<OMM>& satellites,
        const Observer& observer,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid observation planning interval"
            );
        }

        ObservationPlan plan;

        plan.observerName =
            observer.getName();

        plan.startTime = start;
        plan.endTime = end;

        plan.totalSatellites =
            satellites.size();

        // 중복 위성 ID 방지
        std::unordered_set<int> processedIds;

        // 위성별 순차 처리
        for (const auto& satellite : satellites)
        {
            if (!processedIds.insert(
                    satellite.noradId
                ).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite NORAD ID"
                );
            }

            // 위성별 SGP4 초기화
            SGP4Propagator propagator;

            propagator.initialize(satellite);

            // 1. 기하학적 위성 통과 탐색
            const auto passes =
                passPredictor_.predictPasses(
                    propagator,
                    observer,
                    satellite.noradId,
                    satellite.name,
                    start,
                    end
                );

            plan.totalGeometricPasses +=
                passes.size();

            // 2. 광학 관측 후보 분석
            auto windows =
                opticalAnalyzer_.analyzePasses(
                    propagator,
                    observer,
                    passes
                );

            plan.totalOpticalWindows +=
                windows.size();

            // 3. 관측 후보별 점수 계산
            for (auto& window : windows)
            {
                ObservationPlanEntry entry;

                entry.score =
                    calculateScore(window);

                entry.window =
                    std::move(window);

                plan.entries.push_back(
                    std::move(entry)
                );
            }
        }

        // 4. 전체 위성 관측 후보 정렬
        rankEntries(plan.entries);

        return plan;
    }

    // CSV 결과 출력
    void ObservationPlanner::writeCSV(
        const ObservationPlan& plan,
        std::ostream& output
    )
    {
        // 출력 스트림의 기존 설정을 변경하지
        // 않도록 별도 문자열 스트림 사용
        std::ostringstream csv;

        // 소수점 표기를 '.'으로 고정
        csv.imbue(std::locale::classic());

        csv << std::fixed
            << std::setprecision(8);

        // CSV 헤더
        csv
            << "rank,"
            << "norad_id,"
            << "satellite_name,"
            << "observer_name,"
            << "start_utc,"
            << "end_utc,"
            << "best_utc,"
            << "duration_seconds,"
            << "azimuth_deg,"
            << "elevation_deg,"
            << "range_km,"
            << "solar_elevation_deg,"
            << "twilight,"
            << "eclipse_type,"
            << "illumination_fraction,"
            << "elevation_score,"
            << "duration_score,"
            << "illumination_score,"
            << "darkness_score,"
            << "range_score,"
            << "total_score\n";

        for (const auto& entry : plan.entries)
        {
            const auto& window =
                entry.window;

            const auto& best =
                window.bestObservation;

            const auto& score =
                entry.score;

            csv
                << entry.rank << ","
                << window.noradId << ","
                << escapeCSV(window.satelliteName)
                << ","
                << escapeCSV(window.observerName)
                << ","
                << TimeUtils::toISO8601(
                       window.start.timestamp
                   )
                << ","
                << TimeUtils::toISO8601(
                       window.end.timestamp
                   )
                << ","
                << TimeUtils::toISO8601(
                       best.timestamp
                   )
                << ","
                << window.getDurationSeconds()
                << ",";

            // 천정에서는 방위각을 빈 값으로 저장
            if (best.satelliteObservation
                    .azimuthDefined)
            {
                csv << best.satelliteObservation
                           .azimuth;
            }

            csv
                << ","
                << best.satelliteObservation.elevation
                << ","
                << best.satelliteObservation.range
                << ","
                << best.solarObservation.elevation
                << ","
                << escapeCSV(
                       SolarPositionCalculator
                           ::twilightToString(
                               best.solarObservation
                                   .twilight
                           )
                   )
                << ","
                << escapeCSV(
                       EclipseCalculator::typeToString(
                           best.eclipseState.type
                       )
                   )
                << ","
                << best.eclipseState.illuminationFraction
                << ","
                << score.elevationScore
                << ","
                << score.durationScore
                << ","
                << score.illuminationScore
                << ","
                << score.darknessScore
                << ","
                << score.rangeScore
                << ","
                << score.getTotalScore()
                << "\n";
        }

        output << csv.str();

        if (!output)
        {
            throw std::runtime_error(
                "Failed to write observation CSV"
            );
        }
    }
}
