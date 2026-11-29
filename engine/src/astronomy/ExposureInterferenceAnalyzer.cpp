#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/InterferenceIntervalMerger.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>

namespace orbit
{
    // ====================================
    // 1. 분석 대상 위성 목록 검증
    // ====================================

    void ExposureInterferenceAnalyzer::
        validateExpectedSatellites(
            const std::vector<int>& expectedSatelliteIds
        )
    {
        std::unordered_set<int> ids;

        ids.reserve(expectedSatelliteIds.size());

        for (const int noradId : expectedSatelliteIds)
        {
            if (noradId <= 0)
            {
                throw std::invalid_argument(
                    "Expected NORAD ID must be positive."
                );
            }

            if (!ids.insert(noradId).second)
            {
                throw std::invalid_argument(
                    "Duplicate expected NORAD ID: " +
                    std::to_string(noradId)
                );
            }
        }
    }

    // ====================================
    // 2. 원본 FOV 분석 결과 검증
    // ====================================

    void ExposureInterferenceAnalyzer::
        validateSourceAnalysis(
            const FOVCrossingAnalysisResult& analysis
        )
    {
        if (
            analysis.noradId <= 0 ||
            analysis.targetId.empty() ||
            analysis.satelliteName.empty()
        )
        {
            throw std::invalid_argument(
                "Invalid source analysis identity."
            );
        }

        // 원본 분석 시간 범위 검증
        const InterferenceTimeSpan analysisSpan{
            analysis.startTime,
            analysis.endTime
        };

        analysisSpan.validate();

        analysis.config.validate();

        // 실제 시간 샘플링이 수행되었는지 검사
        if (
            analysis.samplingEvaluations < 2 ||

            analysis.candidateSamples >
                analysis.samplingEvaluations ||

            !std::isfinite(
                analysis.maximumSampleGapSeconds
            ) ||

            analysis.maximumSampleGapSeconds <= 0.0
        )
        {
            throw std::invalid_argument(
                "Invalid source sampling statistics."
            );
        }

        // 불연속 의심 이벤트 인덱스 검증
        std::unordered_set<std::size_t> flaggedIndices;

        for (
            const auto index :
            analysis.suspectedDiscontinuousEvents
        )
        {
            if (index >= analysis.events.size())
            {
                throw std::invalid_argument(
                    "Invalid discontinuous event index."
                );
            }

            if (!flaggedIndices.insert(index).second)
            {
                throw std::invalid_argument(
                    "Duplicate discontinuous event index."
                );
            }
        }

        // 개별 통과 이벤트 검증
        for (
            std::size_t i = 0;
            i < analysis.events.size();
            ++i
        )
        {
            const auto& event = analysis.events[i];

            if (!event.isValid())
            {
                throw std::invalid_argument(
                    "Invalid source crossing event."
                );
            }

            // 원본 분석과 이벤트 식별 정보 일치 검사
            if (
                event.noradId != analysis.noradId ||
                event.targetId != analysis.targetId ||
                event.satelliteName != analysis.satelliteName
            )
            {
                throw std::invalid_argument(
                    "Crossing event identity does not "
                    "match source analysis."
                );
            }

            // 원본 분석 범위를 벗어난 이벤트 거부
            if (
                event.getEntryTime() < analysis.startTime ||
                event.getExitTime() > analysis.endTime
            )
            {
                throw std::invalid_argument(
                    "Crossing event exceeds source "
                    "analysis time range."
                );
            }

            // Clipped Event의 시간 경계 검사
            if (
                event.entryClipped &&
                event.getEntryTime() != analysis.startTime
            )
            {
                throw std::invalid_argument(
                    "Invalid clipped entry timestamp."
                );
            }

            if (
                event.exitClipped &&
                event.getExitTime() != analysis.endTime
            )
            {
                throw std::invalid_argument(
                    "Invalid clipped exit timestamp."
                );
            }

            // 최소 각거리 유효성 검사
            const double separation =
                event.getMinimumAngularSeparationDeg();

            if (
                !std::isfinite(separation) ||
                separation < 0.0 ||
                separation > 180.0
            )
            {
                throw std::invalid_argument(
                    "Invalid source minimum "
                    "angular separation."
                );
            }

            // 원본 이벤트는 시간순이며 서로
            // 중첩되지 않아야 한다.
            if (i > 0)
            {
                const auto& previous =
                    analysis.events[i - 1];

                if (
                    previous.getExitTime() >
                    event.getEntryTime()
                )
                {
                    throw std::invalid_argument(
                        "Source crossing events are "
                        "overlapping or unordered."
                    );
                }
            }

            // 정밀 탐색 구간 폭 검증
            const auto validateBoundaryWidth =
                [](const auto& width)
                {
                    if (
                        width.has_value() &&
                        (
                            !std::isfinite(width.value()) ||
                            width.value() < 0.0
                        )
                    )
                    {
                        throw std::invalid_argument(
                            "Invalid source boundary width."
                        );
                    }
                };

            validateBoundaryWidth(
                event.entryBoundaryWidthSeconds
            );

            validateBoundaryWidth(
                event.exitBoundaryWidthSeconds
            );
        }
    }

    // ====================================
    // 3. 전체 입력 검증
    // ====================================

    void ExposureInterferenceAnalyzer::validateInputs(
        const std::vector<FOVCrossingAnalysisResult>& analyses,
        const std::vector<int>& expectedSatelliteIds
    )
    {
        validateExpectedSatellites(
            expectedSatelliteIds
        );

        const std::unordered_set<int> expectedIds(
            expectedSatelliteIds.begin(),
            expectedSatelliteIds.end()
        );

        // 위성과 천체 조합별 분석 결과 중복 방지
        std::set<std::pair<int, std::string>> identities;

        for (const auto& analysis : analyses)
        {
            validateSourceAnalysis(analysis);

            if (
                expectedIds.find(analysis.noradId) ==
                expectedIds.end()
            )
            {
                throw std::invalid_argument(
                    "Unexpected satellite analysis: " +
                    std::to_string(analysis.noradId)
                );
            }

            const auto identity =
                std::make_pair(
                    analysis.noradId,
                    analysis.targetId
                );

            if (!identities.insert(identity).second)
            {
                throw std::invalid_argument(
                    "Duplicate satellite-target "
                    "analysis result."
                );
            }
        }
    }

    // ====================================
    // 4. 불연속 의심 이벤트 확인
    // ====================================

    bool ExposureInterferenceAnalyzer::
        isSuspectedDiscontinuity(
            const FOVCrossingAnalysisResult& analysis,
            std::size_t eventIndex
        )
    {
        const auto& indices =
            analysis.suspectedDiscontinuousEvents;

        return
            std::find(
                indices.begin(),
                indices.end(),
                eventIndex
            ) != indices.end();
    }

    // ====================================
    // 5. 위성별 분석 범위 생성
    // ====================================

    ExposureAnalysisCoverage
    ExposureInterferenceAnalyzer::createCoverage(
        const ExposureInterval& exposure,
        int noradId,
        const FOVCrossingAnalysisResult* analysis,
        std::size_t analysisIndex
    )
    {
        ExposureAnalysisCoverage coverage;

        coverage.noradId = noradId;

        // 분석 대상 위성의 결과가 누락된 경우
        if (analysis == nullptr)
        {
            return coverage;
        }

        coverage.satelliteName =
            analysis->satelliteName;

        coverage.sourceAnalysisIndex =
            analysisIndex;

        coverage.maximumSampleGapSeconds =
            analysis->maximumSampleGapSeconds;

        coverage.usedApproximateFrameTransform =
            analysis->usedApproximateFrameTransform;

        coverage.sourceHasRefinementWarnings =
            analysis->hasRefinementWarnings();

        // 노출 구간과 실제 분석 범위의 교집합
        const auto start =
            std::max(
                exposure.getStartTime(),
                analysis->startTime
            );

        const auto end =
            std::min(
                exposure.getEndTime(),
                analysis->endTime
            );

        if (start < end)
        {
            coverage.analyzedOverlap =
                InterferenceTimeSpan{
                    start,
                    end
                };
        }

        return coverage;
    }

    // ====================================
    // 6. 개별 위성 방해 후보 생성
    // ====================================

    InterferenceInterval
    ExposureInterferenceAnalyzer::createInterference(
        const ExposureInterval& exposure,
        const FOVCrossingAnalysisResult& analysis,
        std::size_t analysisIndex,
        std::size_t eventIndex
    )
    {
        const auto& event =
            analysis.events.at(eventIndex);

        // 노출 구간과 위성 통과 구간의 교집합
        const auto overlapStart =
            std::max(
                exposure.getStartTime(),
                event.getEntryTime()
            );

        const auto overlapEnd =
            std::min(
                exposure.getEndTime(),
                event.getExitTime()
            );

        if (overlapStart >= overlapEnd)
        {
            throw std::logic_error(
                "Cannot create interference without "
                "positive temporal overlap."
            );
        }

        InterferenceInterval interval;

        // 노출 및 위성 식별 정보
        interval.exposureId =
            exposure.getId();

        interval.targetId =
            exposure.getTargetId();

        interval.noradId =
            analysis.noradId;

        interval.satelliteName =
            analysis.satelliteName;

        // 실제 중첩 구간
        interval.span =
            InterferenceTimeSpan{
                overlapStart,
                overlapEnd
            };

        // 원본 분석 추적 정보
        interval.sourceAnalysisIndex =
            analysisIndex;

        interval.sourceEventIndex =
            eventIndex;

        interval.sourceEntryTime =
            event.getEntryTime();

        interval.sourceExitTime =
            event.getExitTime();

        interval.sourceMinimumAngularSeparationDeg =
            event.getMinimumAngularSeparationDeg();

        // 원본 이벤트 경계 상태
        interval.sourceEntryClipped =
            event.entryClipped;

        interval.sourceExitClipped =
            event.exitClipped;

        interval.sourceEntryRefined =
            event.entryRefined;

        interval.sourceExitRefined =
            event.exitRefined;

        interval.sourceEntryBoundaryWidthSeconds =
            event.entryBoundaryWidthSeconds;

        interval.sourceExitBoundaryWidthSeconds =
            event.exitBoundaryWidthSeconds;

        // 분석 품질 정보 전달
        interval.usedApproximateFrameTransform =
            analysis.usedApproximateFrameTransform ||
            event.usedApproximateFrameTransform;

        interval.suspectedDiscontinuity =
            isSuspectedDiscontinuity(
                analysis,
                eventIndex
            );

        if (!interval.isValid())
        {
            throw std::runtime_error(
                "Generated interference interval is invalid."
            );
        }

        return interval;
    }

    // ====================================
    // 7. 단일 노출 분석 내부 구현
    // ====================================

    ExposureInterferenceResult
    ExposureInterferenceAnalyzer::analyzeValidated(
        const ExposureInterval& exposure,
        const std::vector<FOVCrossingAnalysisResult>& analyses,
        const std::vector<int>& expectedSatelliteIds
    )
    {
        ExposureInterferenceResult result(exposure);

        result.coverage.reserve(
            expectedSatelliteIds.size()
        );

        // 분석 대상 위성별로 결과 탐색
        for (const int noradId : expectedSatelliteIds)
        {
            const FOVCrossingAnalysisResult* source =
                nullptr;

            std::size_t sourceIndex = 0;

            // 동일 위성 및 천체 조합 탐색
            for (
                std::size_t i = 0;
                i < analyses.size();
                ++i
            )
            {
                const auto& analysis = analyses[i];

                if (
                    analysis.noradId == noradId &&
                    analysis.targetId == exposure.getTargetId()
                )
                {
                    source = &analysis;
                    sourceIndex = i;

                    break;
                }
            }

            // 분석 결과가 누락된 위성도
            // Coverage 정보에 반드시 포함한다.
            result.coverage.push_back(
                createCoverage(
                    exposure,
                    noradId,
                    source,
                    sourceIndex
                )
            );

            if (source == nullptr)
            {
                continue;
            }

            // 원본 이벤트는 시간순으로 정렬되어 있다.
            //
            // 이분 탐색을 이용해 현재 노출보다
            // 이전에 종료된 이벤트들을 건너뛴다.
            const auto firstEvent =
                std::lower_bound(
                    source->events.begin(),
                    source->events.end(),
                    exposure.getStartTime(),

                    [](
                        const FOVCrossingEvent& event,
                        const TimeUtils::TimePoint& time
                    )
                    {
                        return event.getExitTime() < time;
                    }
                );

            // 노출 시간과 관련된 이벤트만 검사
            for (
                auto position = firstEvent;
                position != source->events.end();
                ++position
            )
            {
                const auto& event = *position;

                const auto& entry =
                    event.getEntryTime();

                const auto& exit =
                    event.getExitTime();

                // 이후 이벤트는 현재 노출과
                // 중첩될 수 없다.
                if (entry >= exposure.getEndTime())
                {
                    break;
                }

                // 지속 시간이 0초인 접촉 이벤트
                if (entry == exit)
                {
                    if (exposure.contains(entry))
                    {
                        ++result.instantaneousContactCount;
                    }

                    continue;
                }

                // 양의 시간 중첩 여부 검사
                if (!exposure.overlaps(entry, exit))
                {
                    continue;
                }

                const auto eventIndex =
                    static_cast<std::size_t>(
                        position - source->events.begin()
                    );

                result.interferenceIntervals.push_back(
                    createInterference(
                        exposure,
                        *source,
                        sourceIndex,
                        eventIndex
                    )
                );
            }
        }

        // ====================================
        // 7-1. 개별 중첩 구간 정렬
        // ====================================

        std::sort(
            result.interferenceIntervals.begin(),
            result.interferenceIntervals.end(),

            [](
                const InterferenceInterval& left,
                const InterferenceInterval& right
            )
            {
                if (
                    left.getStartTime() !=
                    right.getStartTime()
                )
                {
                    return
                        left.getStartTime() <
                        right.getStartTime();
                }

                if (
                    left.getEndTime() !=
                    right.getEndTime()
                )
                {
                    return
                        left.getEndTime() <
                        right.getEndTime();
                }

                return left.noradId < right.noradId;
            }
        );

        // ====================================
        // 7-2. 중복 시간 구간 병합
        // ====================================

        result.mergedIntervals =
            InterferenceIntervalMerger::merge(
                result.interferenceIntervals
            );

        // ====================================
        // 7-3. 최종 결과 검증
        // ====================================

        if (
            !InterferenceIntervalMerger::isMerged(
                result.mergedIntervals
            )
        )
        {
            throw std::runtime_error(
                "Generated merged intervals are invalid."
            );
        }

        for (const auto& interval : result.mergedIntervals)
        {
            if (
                interval.startTime <
                    exposure.getStartTime() ||

                interval.endTime >
                    exposure.getEndTime()
            )
            {
                throw std::runtime_error(
                    "Merged interference interval "
                    "exceeds exposure range."
                );
            }
        }

        return result;
    }

    // ====================================
    // 8. 단일 노출 분석
    // ====================================

    ExposureInterferenceResult
    ExposureInterferenceAnalyzer::analyze(
        const ExposureInterval& exposure,
        const std::vector<FOVCrossingAnalysisResult>& analyses,
        const std::vector<int>& expectedSatelliteIds
    ) const
    {
        validateInputs(
            analyses,
            expectedSatelliteIds
        );

        return analyzeValidated(
            exposure,
            analyses,
            expectedSatelliteIds
        );
    }

    // ====================================
    // 9. 전체 관측 세션 분석
    // ====================================

    SessionInterferenceResult
    ExposureInterferenceAnalyzer::analyze(
        const ObservationSession& session,
        const std::vector<FOVCrossingAnalysisResult>& analyses,
        const std::vector<int>& expectedSatelliteIds
    ) const
    {
        // 세션 분석에서는 원본 입력을 한 번만 검증한다.
        validateInputs(
            analyses,
            expectedSatelliteIds
        );

        SessionInterferenceResult result;

        result.sessionId =
            session.getId();

        result.sessionName =
            session.getName();

        result.exposureResults.reserve(
            session.size()
        );

        // 시간순으로 정렬된 모든 노출 분석
        for (const auto& exposure : session.getExposures())
        {
            result.exposureResults.push_back(
                analyzeValidated(
                    exposure,
                    analyses,
                    expectedSatelliteIds
                )
            );
        }

        return result;
    }

    // ====================================
    // 10. 방해 후보 미검출 구간 추출
    // ====================================

    std::vector<InterferenceTimeSpan>
    ExposureInterferenceAnalyzer::
        findUnobstructedIntervals(
            const ExposureInterferenceResult& result
        ) const
    {
        return
            InterferenceIntervalMerger::
                findUnobstructedIntervals(
                    result.exposure,
                    result.mergedIntervals
                );
    }
}