#include "astronomy/ObservationSession.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace orbit
{
    namespace
    {
        using TimePoint = TimeUtils::TimePoint;
        using Duration = TimePoint::duration;

        // 실수 초 단위를 시스템 시간 자료형으로 변환
        Duration toClockDuration(
            double seconds,
            bool allowZero
        )
        {
            if (
                !std::isfinite(seconds) ||
                seconds < 0.0 ||
                (!allowZero && seconds == 0.0)
            )
            {
                throw std::invalid_argument(
                    "Invalid duration in seconds."
                );
            }

            // 정수형 duration으로 변환하기 전에
            // 시간 표현 범위를 검사한다.
            using FloatingDuration =
                std::chrono::duration<
                    long double,
                    Duration::period
                >;

            const long double ticks =
                FloatingDuration(
                    std::chrono::duration<long double>(
                        seconds
                    )
                ).count();

            if (
                !std::isfinite(ticks) ||
                ticks >= static_cast<long double>(
                    Duration::max().count()
                )
            )
            {
                throw std::overflow_error(
                    "Duration exceeds clock range."
                );
            }

            const Duration duration =
                std::chrono::duration_cast<Duration>(
                    FloatingDuration(ticks)
                );

            // 양수 입력이 시간 표현 정밀도보다
            // 작아 0으로 변환되는 경우를 거부한다.
            if (
                seconds > 0.0 &&
                duration <= Duration::zero()
            )
            {
                throw std::invalid_argument(
                    "Duration is smaller than "
                    "clock resolution."
                );
            }

            return duration;
        }

        // 시간 덧셈 과정의 오버플로 방지
        TimePoint addDurationChecked(
            const TimePoint& time,
            const Duration& duration
        )
        {
            if (
                duration < Duration::zero() ||

                time.time_since_epoch() >
                    Duration::max() - duration
            )
            {
                throw std::overflow_error(
                    "Time addition exceeds clock range."
                );
            }

            return time + duration;
        }

        // 노출 시작 시각 기준 정렬 함수
        bool startsEarlier(
            const ExposureInterval& left,
            const ExposureInterval& right
        )
        {
            return left.getStartTime() <
                   right.getStartTime();
        }
    }

    // ====================================
    // 1. 입력 유효성 검사
    // ====================================

    void ObservationSession::validateText(
        const std::string& value,
        const std::string& fieldName
    )
    {
        if (
            value.find_first_not_of(" \t\r\n\f\v")
                == std::string::npos
        )
        {
            throw std::invalid_argument(
                fieldName + " must not be empty."
            );
        }
    }

    void ObservationSession::validateTimeSpan(
        const TimePoint& start,
        const TimePoint& end
    )
    {
        if (start >= end)
        {
            throw std::invalid_argument(
                "Invalid observation session time span."
            );
        }

        const auto startDuration =
            start.time_since_epoch();

        const auto endDuration =
            end.time_since_epoch();

        if (
            startDuration < Duration::zero() &&

            endDuration >
                Duration::max() + startDuration
        )
        {
            throw std::overflow_error(
                "Session duration exceeds clock range."
            );
        }
    }

    // ====================================
    // 2. 노출 목록 정렬 및 검증
    // ====================================

    void ObservationSession::sortAndValidate(
        std::vector<ExposureInterval>& exposures
    )
    {
        if (exposures.size() > MAX_EXPOSURES)
        {
            throw std::length_error(
                "Maximum exposure count exceeded."
            );
        }

        if (exposures.empty())
        {
            return;
        }

        // 시작 시각 오름차순 정렬
        std::sort(
            exposures.begin(),
            exposures.end(),
            startsEarlier
        );

        // 중복 노출 ID 검출
        std::unordered_set<std::string> ids;

        ids.reserve(exposures.size());

        for (std::size_t i = 0;
             i < exposures.size();
             ++i)
        {
            const auto& current = exposures[i];

            if (!ids.insert(current.getId()).second)
            {
                throw std::invalid_argument(
                    "Duplicate exposure ID: " +
                    current.getId()
                );
            }

            // 정렬된 목록에서는 인접한 구간만
            // 비교하면 시간 중첩을 검출할 수 있다.
            if (
                i > 0 &&
                exposures[i - 1].overlaps(current)
            )
            {
                throw std::invalid_argument(
                    "Overlapping exposure intervals: " +
                    exposures[i - 1].getId() +
                    " and " +
                    current.getId()
                );
            }
        }

        validateTimeSpan(
            exposures.front().getStartTime(),
            exposures.back().getEndTime()
        );
    }

    // ====================================
    // 3. 생성자
    // ====================================

    ObservationSession::ObservationSession(
        const std::string& id,
        const std::string& name
    )
        : id_(id),
          name_(name)
    {
        validateText(id_, "Session ID");
        validateText(name_, "Session name");
    }

    // ====================================
    // 4. 기본 Getter
    // ====================================

    const std::string&
    ObservationSession::getId() const noexcept
    {
        return id_;
    }

    const std::string&
    ObservationSession::getName() const noexcept
    {
        return name_;
    }

    const std::vector<ExposureInterval>&
    ObservationSession::getExposures()
        const noexcept
    {
        return exposures_;
    }

    std::size_t
    ObservationSession::size() const noexcept
    {
        return exposures_.size();
    }

    bool ObservationSession::empty()
        const noexcept
    {
        return exposures_.empty();
    }

    // ====================================
    // 5. 단일 노출 추가
    // ====================================

    void ObservationSession::addExposure(
        const ExposureInterval& exposure
    )
    {
        if (exposures_.size() >= MAX_EXPOSURES)
        {
            throw std::length_error(
                "Maximum exposure count exceeded."
            );
        }

        if (containsExposure(exposure.getId()))
        {
            throw std::invalid_argument(
                "Duplicate exposure ID: " +
                exposure.getId()
            );
        }

        // 이분 탐색으로 정렬 순서를 유지하는
        // 삽입 위치를 찾는다.
        const auto position =
            std::lower_bound(
                exposures_.begin(),
                exposures_.end(),
                exposure,
                startsEarlier
            );

        // 이전 노출과의 시간 중첩 검사
        if (position != exposures_.begin())
        {
            const auto& previous = *(position - 1);

            if (previous.overlaps(exposure))
            {
                throw std::invalid_argument(
                    "Exposure overlaps previous exposure."
                );
            }
        }

        // 다음 노출과의 시간 중첩 검사
        if (
            position != exposures_.end() &&
            position->overlaps(exposure)
        )
        {
            throw std::invalid_argument(
                "Exposure overlaps next exposure."
            );
        }

        // 추가 이후 전체 세션 시간 범위 검사
        if (!exposures_.empty())
        {
            const auto start =
                std::min(
                    exposures_.front().getStartTime(),
                    exposure.getStartTime()
                );

            const auto end =
                std::max(
                    exposures_.back().getEndTime(),
                    exposure.getEndTime()
                );

            validateTimeSpan(start, end);
        }

        exposures_.insert(position, exposure);
    }

    // ====================================
    // 6. 노출 조회
    // ====================================

    const ExposureInterval*
    ObservationSession::findExposure(
        const std::string& exposureId
    ) const noexcept
    {
        for (const auto& exposure : exposures_)
        {
            if (exposure.getId() == exposureId)
            {
                return &exposure;
            }
        }

        return nullptr;
    }

    bool ObservationSession::containsExposure(
        const std::string& exposureId
    ) const noexcept
    {
        return findExposure(exposureId) != nullptr;
    }

    const ExposureInterval&
    ObservationSession::getExposure(
        const std::string& exposureId
    ) const
    {
        const auto* exposure =
            findExposure(exposureId);

        if (exposure == nullptr)
        {
            throw std::out_of_range(
                "Exposure not found: " + exposureId
            );
        }

        return *exposure;
    }

    // ====================================
    // 7. 노출 삭제
    // ====================================

    bool ObservationSession::removeExposure(
        const std::string& exposureId
    )
    {
        const auto position =
            std::find_if(
                exposures_.begin(),
                exposures_.end(),

                [&](const ExposureInterval& exposure)
                {
                    return exposure.getId() ==
                           exposureId;
                }
            );

        if (position == exposures_.end())
        {
            return false;
        }

        exposures_.erase(position);

        return true;
    }

    void ObservationSession::clear() noexcept
    {
        exposures_.clear();
    }

    // ====================================
    // 8. 반복 촬영 일정 생성
    // ====================================

    void ObservationSession::addRepeatedExposures(
        const std::string& exposureIdPrefix,
        const std::string& targetId,
        const TimePoint& start,
        double exposureSeconds,
        double gapSeconds,
        std::size_t count
    )
    {
        validateText(
            exposureIdPrefix,
            "Exposure ID prefix"
        );

        validateText(targetId, "Target ID");

        if (count == 0)
        {
            throw std::invalid_argument(
                "Exposure count must be positive."
            );
        }

        if (count > MAX_EXPOSURES - exposures_.size())
        {
            throw std::length_error(
                "Maximum exposure count exceeded."
            );
        }

        const Duration exposureDuration =
            toClockDuration(
                exposureSeconds,
                false
            );

        const Duration gapDuration =
            toClockDuration(
                gapSeconds,
                true
            );

        // 임시 목록에서 전체 일정 생성 및 검증
        //
        // 중간에 중복이나 잘못된 시간 범위가
        // 발견되더라도 기존 세션을 변경하지 않는다.
        std::vector<ExposureInterval> updated =
            exposures_;

        updated.reserve(
            exposures_.size() + count
        );

        TimePoint currentStart = start;

        for (std::size_t i = 0; i < count; ++i)
        {
            const TimePoint currentEnd =
                addDurationChecked(
                    currentStart,
                    exposureDuration
                );

            const std::string exposureId =
                exposureIdPrefix +
                "-" +
                std::to_string(i + 1);

            updated.emplace_back(
                exposureId,
                targetId,
                currentStart,
                currentEnd
            );

            // 마지막 촬영 뒤에는 대기 시간 없음
            if (i + 1 < count)
            {
                currentStart =
                    addDurationChecked(
                        currentEnd,
                        gapDuration
                    );
            }
        }

        // 모든 신규 및 기존 노출을 함께 검증
        sortAndValidate(updated);

        // 검증 성공 시에만 실제 목록 변경
        exposures_.swap(updated);
    }

    // ====================================
    // 9. 세션 시작 및 종료 시각
    // ====================================

    const TimePoint&
    ObservationSession::getStartTime() const
    {
        if (empty())
        {
            throw std::logic_error(
                "Empty observation session "
                "has no start time."
            );
        }

        return exposures_.front().getStartTime();
    }

    const TimePoint&
    ObservationSession::getEndTime() const
    {
        if (empty())
        {
            throw std::logic_error(
                "Empty observation session "
                "has no end time."
            );
        }

        return exposures_.back().getEndTime();
    }

    double ObservationSession::getDurationSeconds()
        const noexcept
    {
        if (empty())
        {
            return 0.0;
        }

        return std::chrono::duration<double>(
            exposures_.back().getEndTime() -
            exposures_.front().getStartTime()
        ).count();
    }

    // ====================================
    // 10. 관측 세션 통계
    // ====================================

    double
    ObservationSession::getTotalExposureSeconds()
        const noexcept
    {
        double total = 0.0;

        for (const auto& exposure : exposures_)
        {
            total += exposure.getDurationSeconds();
        }

        return total;
    }

    double
    ObservationSession::getIdleDurationSeconds()
        const noexcept
    {
        // 부동소수점 누적 오차로 인한
        // 음수 대기 시간 방지
        return std::max(
            0.0,
            getDurationSeconds() -
                getTotalExposureSeconds()
        );
    }

    double ObservationSession::getDutyCycle()
        const noexcept
    {
        const double duration =
            getDurationSeconds();

        if (duration <= 0.0)
        {
            return 0.0;
        }

        return std::clamp(
            getTotalExposureSeconds() / duration,
            0.0,
            1.0
        );
    }

    // ====================================
    // 11. 천체별 노출 정보
    // ====================================

    std::vector<ExposureInterval>
    ObservationSession::getExposuresForTarget(
        const std::string& targetId
    ) const
    {
        std::vector<ExposureInterval> result;

        for (const auto& exposure : exposures_)
        {
            if (exposure.getTargetId() == targetId)
            {
                result.push_back(exposure);
            }
        }

        return result;
    }

    double
    ObservationSession::getTargetExposureSeconds(
        const std::string& targetId
    ) const noexcept
    {
        double total = 0.0;

        for (const auto& exposure : exposures_)
        {
            if (exposure.getTargetId() == targetId)
            {
                total += exposure.getDurationSeconds();
            }
        }

        return total;
    }
}