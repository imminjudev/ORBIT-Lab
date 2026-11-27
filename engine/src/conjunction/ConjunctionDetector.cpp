
#include "conjunction/ConjunctionDetector.hpp"
#include "conjunction/RelativeMotionCalculator.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>
#include <iomanip>
#include <locale>

namespace orbit
{
    // 생성자
    ConjunctionDetector::ConjunctionDetector(
        const ConjunctionSearchConfig& config
    )
        : config_(config)
    {
        if (!std::isfinite(config_.stepSeconds) ||
            config_.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid conjunction search step"
            );
        }

        if (!std::isfinite(
                config_.screeningThresholdKm
            ) ||
            config_.screeningThresholdKm <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid screening threshold"
            );
        }

        if (!std::isfinite(config_.timeTolerance) ||
            config_.timeTolerance <= 0.0 ||
            config_.timeTolerance > config_.stepSeconds)
        {
            throw std::invalid_argument(
                "Invalid conjunction time tolerance"
            );
        }

        if (config_.maxSamples < 2)
        {
            throw std::invalid_argument(
                "At least two samples are required"
            );
        }
    }

    const ConjunctionSearchConfig&
    ConjunctionDetector::getConfig() const
    {
        return config_;
    }

    // 두 위성의 전체 시간 구간 탐색
    ConjunctionScanResult ConjunctionDetector::scan(
        const SGP4Propagator& primary,
        const SGP4Propagator& secondary,
        const TimeUtils::TimePoint& start,
        const TimeUtils::TimePoint& end
    ) const
    {
        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid conjunction search interval"
            );
        }

        if (!primary.isInitialized() ||
            !secondary.isInitialized())
        {
            throw std::logic_error(
                "SGP4 propagator is not initialized"
            );
        }

        const double stepMinutes =
            config_.stepSeconds / 60.0;

        std::vector<RelativeMotion> samples;

        auto time = start;

        // 시작 시각과 종료 시각을 모두 포함
        while (true)
        {
            if (samples.size() >= config_.maxSamples)
            {
                throw std::runtime_error(
                    "Maximum conjunction sample count exceeded"
                );
            }

            // 같은 시각에서 두 위성의 상대 운동 계산
            samples.push_back(
                RelativeMotionCalculator::evaluate(
                    primary,
                    secondary,
                    time
                )
            );

            if (time == end)
            {
                break;
            }

            const double remainingMinutes =
                TimeUtils::minutesBetween(
                    time,
                    end
                );

            auto nextTime = end;

            if (remainingMinutes > stepMinutes)
            {
                nextTime = TimeUtils::addMinutes(
                    time,
                    stepMinutes
                );
            }

            // 탐색 종료 범위를 초과하지 않도록 제한
            if (nextTime > end)
            {
                nextTime = end;
            }

            // 무한 반복 방지
            if (nextTime <= time)
            {
                throw std::runtime_error(
                    "Conjunction search step is too small"
                );
            }

            time = nextTime;
        }

        // 이미 계산한 샘플을 분석 단계로 이동
        return analyzeSamples(std::move(samples));
    }

    // 이미 계산된 상대 운동 샘플 분석
    ConjunctionScanResult
    ConjunctionDetector::analyzeSamples(
        std::vector<RelativeMotion> samples
    ) const
    {
        if (samples.size() < 2 ||
            samples.size() > config_.maxSamples)
        {
            throw std::invalid_argument(
                "Invalid conjunction sample count"
            );
        }

        const int primaryId =
            samples.front().primaryNoradId;

        const int secondaryId =
            samples.front().secondaryNoradId;

        if (primaryId <= 0 ||
            secondaryId <= 0 ||
            primaryId == secondaryId)
        {
            throw std::invalid_argument(
                "Invalid satellite pair"
            );
        }

        // 입력 샘플 유효성 검사
        for (std::size_t i = 0;
             i < samples.size();
             ++i)
        {
            const auto& sample = samples[i];

            if (sample.primaryNoradId != primaryId ||
                sample.secondaryNoradId != secondaryId)
            {
                throw std::invalid_argument(
                    "Satellite pair mismatch"
                );
            }

            if (!std::isfinite(sample.distance) ||
                sample.distance < 0.0 ||
                !std::isfinite(sample.relativeSpeed) ||
                sample.relativeSpeed < 0.0)
            {
                throw std::invalid_argument(
                    "Invalid relative motion sample"
                );
            }

            if (sample.rangeRate.has_value() &&
                !std::isfinite(*sample.rangeRate))
            {
                throw std::invalid_argument(
                    "Invalid sample range rate"
                );
            }

            // 시간순 정렬 및 중복 시각 검증
            if (i > 0 &&
                samples[i - 1].timestamp >=
                    sample.timestamp)
            {
                throw std::invalid_argument(
                    "Samples must have increasing timestamps"
                );
            }
        }

        ConjunctionScanResult result;

        result.primaryNoradId = primaryId;
        result.secondaryNoradId = secondaryId;

        result.searchStart =
            samples.front().timestamp;

        result.searchEnd =
            samples.back().timestamp;

        result.screeningThresholdKm =
            config_.screeningThresholdKm;

        result.samples = std::move(samples);

        // 전체 샘플의 최솟값 및 최댓값 탐색
        for (std::size_t i = 1;
             i < result.samples.size();
             ++i)
        {
            const double distance =
                result.samples[i].distance;

            if (distance <
                result.samples[result.minimumIndex]
                    .distance)
            {
                result.minimumIndex = i;
            }

            if (distance >
                result.samples[result.maximumIndex]
                    .distance)
            {
                result.maximumIndex = i;
            }
        }

        // 지역 최솟값 후보 탐색
        detectLocalMinima(result);

        // 기준 거리 이하의 연속 구간 탐색
        detectScreeningWindows(result);

        return result;
    }

    // 지역 최솟값 탐색
    void ConjunctionDetector::detectLocalMinima(
        ConjunctionScanResult& result
    ) const
    {
        const auto& samples = result.samples;

        const std::size_t count = samples.size();

        result.localMinima.clear();

        std::size_t first = 0;

        while (first < count)
        {
            std::size_t last = first;

            const double distance =
                samples[first].distance;

            // 같은 거리값이 연속되는 구간 탐색
            while (last + 1 < count &&
                   samples[last + 1].distance ==
                       distance)
            {
                ++last;
            }

            // 왼쪽 이웃이 없거나 더 큰 경우
            const bool leftHigher =
                first == 0 ||
                samples[first - 1].distance > distance;

            // 오른쪽 이웃이 없거나 더 큰 경우
            const bool rightHigher =
                last == count - 1 ||
                samples[last + 1].distance > distance;

            // 지역 최솟값 또는 경계 최솟값
            if (leftHigher && rightHigher)
            {
                LocalMinimumCandidate candidate;

                candidate.plateauStartIndex = first;
                candidate.plateauEndIndex = last;

                // 평탄 구간의 중앙 샘플을 대표값으로 선택
                candidate.minimumIndex =
                    first + (last - first) / 2;

                // 이후 정밀 탐색에 필요한 이웃 샘플
                candidate.leftIndex =
                    first > 0 ? first - 1 : first;

                candidate.rightIndex =
                    last + 1 < count ? last + 1 : last;

                candidate.minimumAtBoundary =
                    first == 0 || last == count - 1;

                result.localMinima.push_back(
                    candidate
                );
            }

            // 다음 거리 구간으로 이동
            first = last + 1;
        }
    }

    // 기준 거리 이하의 연속 샘플 구간 탐색
    void ConjunctionDetector::detectScreeningWindows(
        ConjunctionScanResult& result
    ) const
    {
        const auto& samples = result.samples;

        const std::size_t count = samples.size();

        const double threshold =
            config_.screeningThresholdKm;

        result.screeningWindows.clear();

        std::size_t i = 0;

        while (i < count)
        {
            // 기준 거리 밖의 샘플은 건너뜀
            if (samples[i].distance > threshold)
            {
                ++i;
                continue;
            }

            ScreeningWindow window;

            window.startIndex = i;
            window.minimumIndex = i;

            // 기준 거리 이하의 연속 구간
            while (i < count &&
                   samples[i].distance <= threshold)
            {
                if (samples[i].distance <
                    samples[window.minimumIndex]
                        .distance)
                {
                    window.minimumIndex = i;
                }

                ++i;
            }

            window.endIndex = i - 1;

            window.clippedAtStart =
                window.startIndex == 0;

            window.clippedAtEnd =
                window.endIndex == count - 1;

            result.screeningWindows.push_back(
                window
            );
        }
    }

    // CSV 출력
    void ConjunctionDetector::writeCSV(
        const ConjunctionScanResult& result,
        std::ostream& output
    )
    {
        output.imbue(std::locale::classic());

        output << std::fixed
               << std::setprecision(8);

        output
            << "utc,"
            << "elapsed_seconds,"
            << "primary_norad_id,"
            << "secondary_norad_id,"
            << "relative_x_km,"
            << "relative_y_km,"
            << "relative_z_km,"
            << "relative_vx_km_s,"
            << "relative_vy_km_s,"
            << "relative_vz_km_s,"
            << "distance_km,"
            << "relative_speed_km_s,"
            << "range_rate_km_s,"
            << "motion_state,"
            << "within_threshold\n";

        for (const auto& sample : result.samples)
        {
            const double elapsedSeconds =
                TimeUtils::minutesBetween(
                    result.searchStart,
                    sample.timestamp
                ) * 60.0;

            output
                << TimeUtils::toISO8601(
                       sample.timestamp
                   )
                << ","
                << elapsedSeconds
                << ","
                << sample.primaryNoradId
                << ","
                << sample.secondaryNoradId
                << ","
                << sample.relativePosition.getX()
                << ","
                << sample.relativePosition.getY()
                << ","
                << sample.relativePosition.getZ()
                << ","
                << sample.relativeVelocity.getX()
                << ","
                << sample.relativeVelocity.getY()
                << ","
                << sample.relativeVelocity.getZ()
                << ","
                << sample.distance
                << ","
                << sample.relativeSpeed
                << ",";

            // 정의되지 않은 거리 변화율은 빈 값으로 저장
            if (sample.rangeRate.has_value())
            {
                output << *sample.rangeRate;
            }

            output
                << ","
                << RelativeMotionCalculator
                       ::motionStateToString(
                           sample.motionState
                       )
                << ","
                << (
                    sample.distance <=
                        result.screeningThresholdKm
                    ? 1
                    : 0
                )
                << "\n";
        }

        if (!output)
        {
            throw std::runtime_error(
                "Failed to write conjunction CSV"
            );
        }
    }
}
