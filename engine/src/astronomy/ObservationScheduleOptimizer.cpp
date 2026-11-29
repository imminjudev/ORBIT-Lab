#include "astronomy/ObservationScheduleOptimizer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

namespace orbit
{
    namespace
    {
        using TimePoint = TimeUtils::TimePoint;
        using Duration = TimePoint::duration;

        using Strategy = ObservationOptimizationStrategy;
        using Config = ObservationOptimizationConfig;
        using Candidate = ObservationScheduleCandidate;

        // 1. 시간 단위 변환
        Duration toClockDuration(double seconds)
        {
            using FloatingDuration =
                std::chrono::duration<long double, Duration::period>;

            const long double ticks = FloatingDuration(
                std::chrono::duration<long double>(seconds)
            ).count();

            if (ticks < 1.0L)
            {
                throw std::invalid_argument(
                    "Step is below clock resolution."
                );
            }

            if (ticks >= static_cast<long double>(
                Duration::max().count()))
            {
                return Duration::max();
            }

            return Duration(
                static_cast<Duration::rep>(ticks)
            );
        }

        double toSeconds(Duration duration)
        {
            return std::chrono::duration<double>(
                duration
            ).count();
        }

        double elapsedMilliseconds(
            std::chrono::steady_clock::time_point start
        )
        {
            return std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start
            ).count();
        }

        // 2. 평가 횟수 오버플로 검사
        void checkedAdd(
            std::size_t& total,
            std::size_t value
        )
        {
            if (value >
                std::numeric_limits<std::size_t>::max() - total)
            {
                throw std::overflow_error(
                    "Evaluation count overflow."
                );
            }

            total += value;
        }

        std::size_t toSize(std::uintmax_t value)
        {
            if (value >
                std::numeric_limits<std::size_t>::max())
            {
                throw std::overflow_error(
                    "Search position count overflow."
                );
            }

            return static_cast<std::size_t>(value);
        }

        // 3. 전체 탐색 후보 수 계산
        //
        // 마지막 시작 가능 시각은 격자에 포함되지
        // 않더라도 별도로 평가한다.
        std::size_t calculateSearchPositions(
            Duration range,
            Duration step
        )
        {
            std::size_t count = toSize(
                static_cast<std::uintmax_t>(
                    range / step
                )
            );

            checkedAdd(count, 1);

            if (range % step != Duration::zero())
            {
                checkedAdd(count, 1);
            }

            return count;
        }

        // 4. 후보 하나에 필요한 관측 환경 평가 횟수
        std::size_t calculateVisibilityEvaluations(
            const ObservationOptimizationRequest& request,
            Duration step
        )
        {
            std::size_t total = 0;

            for (const auto& exposure :
                 request.getBaselineSession().getExposures())
            {
                const Duration duration =
                    exposure.getEndTime() -
                    exposure.getStartTime();

                std::size_t count = toSize(
                    static_cast<std::uintmax_t>(
                        duration / step
                    )
                );

                // 시작 시각 포함
                checkedAdd(count, 1);

                // 마지막 부분 구간의 종료 시각 포함
                if (duration % step != Duration::zero())
                {
                    checkedAdd(count, 1);
                }

                checkedAdd(total, count);
            }

            return total;
        }

        // 5. 분석 엔진 설정 통일
        Config normalizeConfig(Config config)
        {
            config.validate();

            // FOV 탐색 단계에서 유효한 천체 관측 구간이
            // 불필요하게 제외되지 않도록 설정한다.
            config.crossingConfig.minimumTargetAltitudeDeg =
                std::min(
                    config.crossingConfig.minimumTargetAltitudeDeg,
                    config.minimumTargetAltitudeDeg
                );

            // 암야 조건은 스케줄 제약 조건에서 검사한다.
            // 위성 반사광 계산 자체는 암야 조건으로 제한하지 않는다.
            config.brightnessConfig.brightnessConfig
                .requireDarkSky = false;

            config.validate();

            return config;
        }
    }

    // 6. 생성자
    ObservationScheduleOptimizer::
        ObservationScheduleOptimizer(
            const ObservationOptimizationConfig& config
        )
        : config_(normalizeConfig(config)),
          scorer_(config_)
    {
        toClockDuration(config_.searchStepSeconds);
        toClockDuration(config_.visibilityStepSeconds);
    }

    const ObservationOptimizationConfig&
    ObservationScheduleOptimizer::getConfig() const noexcept
    {
        return config_;
    }

    // 7. 개별 후보 스케줄 평가
    ObservationScheduleCandidate
    ObservationScheduleOptimizer::evaluateCandidate(
        const ObservationOptimizationRequest& request,
        const TimePoint& start,
        std::size_t index,
        const std::vector<FOVCrossingAnalysisResult>& analyses,
        const std::vector<int>& expectedSatelliteIds,
        const PhotometricCatalog& properties,
        const VisibilityEvaluator& visibilityEvaluator,
        const BrightnessEvaluator& brightnessEvaluator,
        std::size_t remainingVisibilityEvaluations
    ) const
    {
        const auto evaluationStart =
            std::chrono::steady_clock::now();

        const auto session = request.createSession(start);

        Candidate candidate;

        candidate.candidateIndex = index;

        candidate.startTime = session.getStartTime();
        candidate.endTime = session.getEndTime();

        candidate.delaySeconds = toSeconds(
            start - request.getEarliestStartTime()
        );

        candidate.sessionDurationSeconds =
            session.getDurationSeconds();

        candidate.totalExposureSeconds =
            session.getTotalExposureSeconds();

        candidate.exposureCount = session.size();

        // 7-1. 천체 관측 환경 분석
        auto visibilityConfig = config_;

        visibilityConfig.maxVisibilityEvaluations =
            remainingVisibilityEvaluations;

        const ObservationVisibilityAnalyzer
            visibilityAnalyzer(visibilityConfig);

        const auto visibility = visibilityAnalyzer.analyze(
            session,
            request.getTargetId(),
            visibilityEvaluator
        );

        candidate.minimumTargetAltitudeDeg =
            visibility.minimumTargetAltitudeDeg;

        candidate.maximumTargetAltitudeDeg =
            visibility.maximumTargetAltitudeDeg;

        candidate.averageTargetAltitudeDeg =
            visibility.averageTargetAltitudeDeg;

        candidate.minimumSolarAltitudeDeg =
            visibility.minimumSolarAltitudeDeg;

        candidate.maximumSolarAltitudeDeg =
            visibility.maximumSolarAltitudeDeg;

        candidate.targetVisibilitySatisfied =
            visibility.targetVisibilitySatisfied;

        candidate.darkSkySatisfied =
            visibility.darkSkySatisfied;

        candidate.visibilityEvaluations =
            visibility.evaluations;

        candidate.qualityWarnings =
            visibility.usedApproximateModel;

        // 7-2. 관측 불가능 후보 조기 제거
        if (!visibility.isFullyEligible())
        {
            scorer_.score(candidate, request);

            candidate.evaluationMilliseconds =
                elapsedMilliseconds(evaluationStart);

            return candidate;
        }

        // 7-3. 기하학적 방해 분석
        const ExposureInterferenceAnalyzer exposureAnalyzer;

        const auto geometric = exposureAnalyzer.analyze(
            session,
            analyses,
            expectedSatelliteIds
        );

        candidate.geometricAnalysisPerformed = true;

        candidate.geometricOverlapSeconds =
            geometric.getTotalInterferenceSeconds();

        candidate.geometricAffectedExposureCount =
            geometric.getAffectedExposureCount();

        candidate.geometricCoverageComplete =
            geometric.hasCompleteCoverage();

        candidate.qualityWarnings |=
            geometric.hasQualityWarnings();

        // 7-4. 밝기 기반 방해 분석
        if (config_.usesBrightnessAnalysis())
        {
            const BrightnessInterferenceAnalyzer
                brightnessAnalyzer(config_.brightnessConfig);

            const auto brightness = brightnessAnalyzer.analyze(
                geometric,
                properties,
                brightnessEvaluator
            );

            candidate.brightnessAnalysisPerformed = true;

            candidate.brightOverlapSeconds =
                brightness.getTotalBrightOverlapSeconds();

            candidate.unknownOverlapSeconds =
                brightness.getTotalUnknownOverlapSeconds();

            candidate.brightAffectedExposureCount =
                brightness.getBrightAffectedExposureCount();

            candidate.brightnessCoverageComplete =
                brightness.hasCompleteCoverage();

            candidate.brightnessEvaluations =
                brightness.totalEvaluations;

            candidate.qualityWarnings |=
                brightness.hasQualityWarnings();

            // 가장 밝은 위성 샘플 탐색
            for (const auto& exposure :
                 brightness.exposureResults)
            {
                const auto magnitude =
                    exposure.getBrightestMagnitude();

                if (magnitude &&
                    (!candidate.brightestMagnitude ||
                    *magnitude < *candidate.brightestMagnitude))
                {
                    candidate.brightestMagnitude = magnitude;
                }
            }
        }

        // 7-5. 목적 함수 및 후보 상태 계산
        scorer_.score(candidate, request);

        candidate.evaluationMilliseconds =
            elapsedMilliseconds(evaluationStart);

        return candidate;
    }

    // 8. 후보 순위 산정
    void ObservationScheduleOptimizer::rankCandidates(
        ObservationOptimizationResult& result
    )
    {
        std::vector<std::size_t> eligibleIndices;

        result.bestCandidateIndex.reset();

        for (std::size_t i = 0;
             i < result.candidates.size(); ++i)
        {
            auto& candidate = result.candidates[i];

            candidate.rank = 0;

            if (candidate.isEligible() &&
                candidate.hasFiniteCost())
            {
                eligibleIndices.push_back(i);
            }
        }

        // 정확한 비용 오름차순 정렬
        // 비용이 동일하면 먼저 시작하는 후보 우선
        std::sort(
            eligibleIndices.begin(),
            eligibleIndices.end(),
            [&](std::size_t a, std::size_t b)
            {
                const auto& left = result.candidates[a];
                const auto& right = result.candidates[b];

                if (left.objectiveCost != right.objectiveCost)
                {
                    return left.objectiveCost <
                        right.objectiveCost;
                }

                if (left.startTime != right.startTime)
                {
                    return left.startTime < right.startTime;
                }

                return a < b;
            }
        );

        for (std::size_t i = 0;
             i < eligibleIndices.size(); ++i)
        {
            result.candidates[eligibleIndices[i]].rank =
                i + 1;
        }

        if (!eligibleIndices.empty())
        {
            result.bestCandidateIndex =
                eligibleIndices.front();
        }
    }

    // 9. 기존 FOV 분석 결과 기반 스케줄 최적화
    ObservationOptimizationResult
    ObservationScheduleOptimizer::optimize(
        const ObservationOptimizationRequest& request,
        const std::vector<FOVCrossingAnalysisResult>& analyses,
        const std::vector<int>& expectedSatelliteIds,
        const PhotometricCatalog& properties,
        const VisibilityEvaluator& visibilityEvaluator,
        const BrightnessEvaluator& brightnessEvaluator
    ) const
    {
        const auto executionStart =
            std::chrono::steady_clock::now();

        if (!visibilityEvaluator)
        {
            throw std::invalid_argument(
                "Visibility evaluator must not be empty."
            );
        }

        if (config_.usesBrightnessAnalysis() &&
            !brightnessEvaluator)
        {
            throw std::invalid_argument(
                "Brightness evaluator must not be empty."
            );
        }

        if (expectedSatelliteIds.empty())
        {
            throw std::invalid_argument(
                "Expected satellite IDs must not be empty."
            );
        }

        ObservationOptimizationResult result(
            request,
            config_
        );

        // 9-1. 기존 분석 결과 검사
        for (const auto& analysis : analyses)
        {
            if (analysis.targetId != request.getTargetId())
            {
                throw std::invalid_argument(
                    "Crossing analysis target mismatch."
                );
            }

            if (analysis.config.minimumTargetAltitudeDeg >
                config_.minimumTargetAltitudeDeg)
            {
                throw std::invalid_argument(
                    "Crossing target altitude constraint "
                    "is stricter than optimization constraint."
                );
            }

            checkedAdd(
                result.totalCrossingEvaluations,
                analysis.getTotalEvaluations()
            );
        }

        // 9-2. 탐색 시간 격자 생성 준비
        const TimePoint earliest =
            request.getEarliestStartTime();

        const TimePoint latest =
            request.getLatestStartTime();

        const Duration step =
            toClockDuration(config_.searchStepSeconds);

        const Duration visibilityStep =
            toClockDuration(config_.visibilityStepSeconds);

        result.totalSearchPositions =
            calculateSearchPositions(
                latest - earliest,
                step
            );

        const std::size_t evaluationsPerCandidate =
            calculateVisibilityEvaluations(
                request,
                visibilityStep
            );

        result.candidates.reserve(
            std::min(
                result.totalSearchPositions,
                config_.maxCandidates
            )
        );

        const auto optimizationStart =
            std::chrono::steady_clock::now();

        TimePoint current = earliest;

        std::optional<double> greedyBestCost;

        // 9-3. 후보 순차 탐색
        while (true)
        {
            // 후보 수 제한
            if (result.candidates.size() >=
                config_.maxCandidates)
            {
                result.candidateLimitReached = true;
                break;
            }

            // 전체 관측 환경 평가 횟수 제한
            const std::size_t remainingEvaluations =
                config_.maxVisibilityEvaluations -
                result.totalVisibilityEvaluations;

            if (evaluationsPerCandidate > remainingEvaluations)
            {
                result.stoppedEarly = true;
                break;
            }

            const std::size_t index =
                result.candidates.size();

            auto candidate = evaluateCandidate(
                request,
                current,
                index,
                analyses,
                expectedSatelliteIds,
                properties,
                visibilityEvaluator,
                brightnessEvaluator,
                remainingEvaluations
            );

            checkedAdd(
                result.totalVisibilityEvaluations,
                candidate.visibilityEvaluations
            );

            checkedAdd(
                result.totalBrightnessEvaluations,
                candidate.brightnessEvaluations
            );

            // 첫 번째 후보는 최적화 이전 기준 스케줄
            if (index == 0)
            {
                result.baselineCandidateIndex = index;
            }

            // 9-4. Greedy Search 조기 종료 조건
            //
            // 첫 적격 후보를 발견한 뒤 비용이 더 이상
            // 유의하게 감소하지 않으면 탐색을 종료한다.
            bool stopGreedy = false;

            if (config_.strategy == Strategy::GreedySearch)
            {
                if (candidate.isEligible())
                {
                    if (!greedyBestCost ||
                        *greedyBestCost -
                            candidate.objectiveCost >
                                config_.scoreTolerance)
                    {
                        greedyBestCost =
                            candidate.objectiveCost;
                    }
                    else
                    {
                        stopGreedy = true;
                    }
                }
                else if (greedyBestCost)
                {
                    stopGreedy = true;
                }
            }

            result.candidates.push_back(
                std::move(candidate)
            );

            // 마지막 시작 가능 시각까지 평가 완료
            if (current == latest)
            {
                result.searchCompleted = true;
                break;
            }

            if (stopGreedy)
            {
                result.stoppedEarly = true;
                break;
            }

            // 마지막 격자 구간은 남은 시간만큼 이동
            current += std::min(
                step,
                latest - current
            );
        }

        // 9-5. 최적 후보 및 순위 결정
        rankCandidates(result);

        result.optimizationMilliseconds =
            elapsedMilliseconds(optimizationStart);

        result.executionMilliseconds =
            elapsedMilliseconds(executionStart);

        return result;
    }

    // 10. 실제 위성 궤도 데이터 기반 최적화
    ObservationOptimizationResult
    ObservationScheduleOptimizer::optimize(
        const ObservationOptimizationRequest& request,
        const AstronomicalTarget& target,
        const Observer& observer,
        const FieldOfView& fieldOfView,
        const PropagatorCatalog& propagators,
        const PhotometricCatalog& properties
    ) const
    {
        const auto executionStart =
            std::chrono::steady_clock::now();

        if (target.getId() != request.getTargetId())
        {
            throw std::invalid_argument(
                "Optimization target ID mismatch."
            );
        }

        if (propagators.empty())
        {
            throw std::invalid_argument(
                "Propagator catalog must not be empty."
            );
        }

        // 10-1. 위성 목록 생성
        std::vector<int> expectedSatelliteIds;

        expectedSatelliteIds.reserve(propagators.size());

        for (const auto& [noradId, propagator] : propagators)
        {
            if (noradId <= 0 ||
                !propagator.isInitialized())
            {
                throw std::invalid_argument(
                    "Invalid satellite propagator."
                );
            }

            expectedSatelliteIds.push_back(noradId);
        }

        std::sort(
            expectedSatelliteIds.begin(),
            expectedSatelliteIds.end()
        );

        // 10-2. 전체 탐색 범위 FOV 통과 분석
        //
        // 후보마다 궤도를 다시 탐색하지 않고
        // 위성별 통과 결과를 한 번 계산하여 재사용한다.
        const auto crossingStart =
            std::chrono::steady_clock::now();

        const FOVCrossingAnalyzer crossingAnalyzer(
            config_.crossingConfig
        );

        std::vector<FOVCrossingAnalysisResult> analyses;

        analyses.reserve(expectedSatelliteIds.size());

        for (const int noradId : expectedSatelliteIds)
        {
            const auto& propagator =
                propagators.at(noradId);

            auto analysis = crossingAnalyzer.analyze(
                propagator,
                observer,
                target,
                fieldOfView,
                "NORAD-" + std::to_string(noradId),
                request.getEarliestStartTime(),
                request.getLatestEndTime(),
                request.getPositionAngleDeg()
            );

            if (analysis.noradId != noradId)
            {
                throw std::invalid_argument(
                    "Propagator NORAD ID mismatch."
                );
            }

            analyses.push_back(std::move(analysis));
        }

        const double crossingMilliseconds =
            elapsedMilliseconds(crossingStart);

        // 10-3. 관측 환경 평가 함수
        const ObservationVisibilityAnalyzer
            visibilityAnalyzer(config_);

        const VisibilityEvaluator visibilityEvaluator =
            [&](const TimePoint& time)
            {
                return visibilityAnalyzer.evaluate(
                    target,
                    observer,
                    time
                );
            };

        // 10-4. 위성 밝기 평가 함수
        const SatelliteBrightnessCalculator brightnessCalculator(
            config_.brightnessConfig.brightnessConfig
        );

        const BrightnessEvaluator brightnessEvaluator =
            [&](const SatellitePhotometricProperties& property,
                const TimePoint& time)
            {
                const int noradId = property.getNoradId();

                const auto it =
                    propagators.find(noradId);

                if (it == propagators.end())
                {
                    throw std::invalid_argument(
                        "Missing satellite propagator."
                    );
                }

                return brightnessCalculator.calculate(
                    it->second,
                    observer,
                    property,
                    time
                );
            };

        // 10-5. 관측 스케줄 최적화 실행
        auto result = optimize(
            request,
            analyses,
            expectedSatelliteIds,
            properties,
            visibilityEvaluator,
            brightnessEvaluator
        );

        result.crossingAnalysisMilliseconds =
            crossingMilliseconds;

        result.executionMilliseconds =
            elapsedMilliseconds(executionStart);

        return result;
    }

    // 11. 탐색 알고리즘 문자열 변환
    const char* ObservationScheduleOptimizer::strategyToString(
        ObservationOptimizationStrategy strategy
    ) noexcept
    {
        switch (strategy)
        {
        case Strategy::ExhaustiveSearch:
            return "Exhaustive Search";

        case Strategy::GreedySearch:
            return "Greedy Search";
        }

        return "Unknown";
    }
}