
#include "propagation/SGP4Propagator.hpp"

#include <numbers>
#include <stdexcept>
#include <string>
#include <cstring>
#include <cmath>

namespace orbit
{
    namespace
    {
        constexpr double PI =
            std::numbers::pi_v<double>;

        constexpr double DEG_TO_RAD =
            PI / 180.0;

        constexpr double MINUTES_PER_DAY =
            1440.0;

        constexpr double REV_DAY_TO_RAD_MIN =
            2.0 * PI / MINUTES_PER_DAY;

        constexpr double SGP4_EPOCH_JD =
            2433281.5;
    }

    // OMM 데이터 기반 초기화
    void SGP4Propagator::initialize(
        const OMM& omm
    )
    {
        initialized_ = false;
        record_ = elsetrec{};

        if (omm.noradId <= 0 ||
            omm.ephemerisType != 0 ||
            !std::isfinite(omm.meanMotion) ||
            omm.meanMotion <= 0.0 ||
            !std::isfinite(omm.eccentricity) ||
            omm.eccentricity < 0.0 ||
            omm.eccentricity >= 1.0)
        {
            throw std::invalid_argument(
                "Invalid or unsupported orbital elements"
            );
        }

        noradId_ = omm.noradId;

        epoch_ =
            TimeUtils::parseISO8601(omm.epoch);

        // SGP4 기준 날짜로부터 경과한 일수
        const double epochDays =
            TimeUtils::toJulianDate(epoch_)
            - SGP4_EPOCH_JD;

        // 단위 변환
        const double inclination =
            omm.inclination * DEG_TO_RAD;

        const double raan =
            omm.raan * DEG_TO_RAD;

        const double argumentOfPerigee =
            omm.argumentOfPerigee * DEG_TO_RAD;

        const double meanAnomaly =
            omm.meanAnomaly * DEG_TO_RAD;

        const double meanMotion =
            omm.meanMotion
            * REV_DAY_TO_RAD_MIN;

        const double ndot =
            omm.meanMotionDot
            * REV_DAY_TO_RAD_MIN
            / MINUTES_PER_DAY;

        const double nddot =
            omm.meanMotionDDot
            * REV_DAY_TO_RAD_MIN
            / (MINUTES_PER_DAY * MINUTES_PER_DAY);

        // 외부 라이브러리의 식별번호 버퍼
        char satelliteNumber[6]{};

        const std::string id =
            std::to_string(noradId_);

        // 5자리를 초과하는 ID는 내부 식별용
        // 대체 번호 사용. 실제 ID는 noradId_에 보존.
        const std::string libraryId =
            id.size() <= 5 ? id : "00000";

        std::memcpy(
            satelliteNumber,
            libraryId.data(),
            libraryId.size()
        );

        // SGP4 초기화
        const bool success =
            SGP4Funcs::sgp4init(
                wgs72,
                'i',
                satelliteNumber,
                epochDays,
                omm.bstar,
                ndot,
                nddot,
                omm.eccentricity,
                argumentOfPerigee,
                inclination,
                meanAnomaly,
                meanMotion,
                raan,
                record_
            );

        if (!success || record_.error != 0)
        {
            throw std::runtime_error(
                "SGP4 initialization failed. Error: "
                + std::to_string(record_.error)
            );
        }

        initialized_ = true;
    }

    // TLE 데이터 기반 초기화
    void SGP4Propagator::initialize(
        const TLE& tle
    )
    {
        initialized_ = false;
        record_ = elsetrec{};

        if (tle.line1.size() != 69 ||
            tle.line2.size() != 69 ||
            tle.noradId <= 0)
        {
            throw std::invalid_argument(
                "Invalid TLE record"
            );
        }

        // SGP4 라이브러리는 원본 문자열을 수정하므로
        // 별도의 버퍼에 복사
        char line1[130]{};
        char line2[130]{};

        std::memcpy(
            line1,
            tle.line1.data(),
            tle.line1.size()
        );

        std::memcpy(
            line2,
            tle.line2.data(),
            tle.line2.size()
        );

        double startMinutes = 0.0;
        double stopMinutes = 0.0;
        double deltaMinutes = 0.0;

        // TLE 파싱 및 SGP4 초기화
        SGP4Funcs::twoline2rv(
            line1,
            line2,
            'c',
            'm',
            'i',
            wgs72,
            startMinutes,
            stopMinutes,
            deltaMinutes,
            record_
        );

        if (record_.error != 0)
        {
            throw std::runtime_error(
                "TLE initialization failed. Error: "
                + std::to_string(record_.error)
            );
        }

        noradId_ = tle.noradId;

        epoch_ = TimeUtils::fromTLEEpoch(
            tle.epochYear,
            tle.epochDay
        );

        initialized_ = true;
    }

    // 특정 UTC 시각의 위성 위치 및 속도 계산
    SatelliteState SGP4Propagator::propagate(
        const TimeUtils::TimePoint& time
    ) const
    {
        if (!initialized_)
        {
            throw std::logic_error(
                "SGP4 is not initialized"
            );
        }

        const double minutes =
            TimeUtils::minutesBetween(
                epoch_,
                time
            );

        SatelliteState state =
            propagateMinutes(minutes);

        state.timestamp = time;

        return state;
    }

    // Epoch 기준 경과 시간으로 궤도 계산
    SatelliteState SGP4Propagator::propagateMinutes(
        double minutes
    ) const
    {
        if (!initialized_)
        {
            throw std::logic_error(
                "SGP4 is not initialized"
            );
        }

        if (!std::isfinite(minutes))
        {
            throw std::invalid_argument(
                "Invalid propagation time"
            );
        }

        const auto timestamp =
            TimeUtils::addMinutes(epoch_, minutes);

        // SGP4 내부 상태 변경 방지
        elsetrec localRecord = record_;

        double position[3]{};
        double velocity[3]{};

        const bool success =
            SGP4Funcs::sgp4(
                localRecord,
                minutes,
                position,
                velocity
            );

        if (!success || localRecord.error != 0)
        {
            throw std::runtime_error(
                "SGP4 propagation failed. Error: "
                + std::to_string(localRecord.error)
            );
        }

        for (int i = 0; i < 3; ++i)
        {
            if (!std::isfinite(position[i]) ||
                !std::isfinite(velocity[i]))
            {
                throw std::runtime_error(
                    "Non-finite SGP4 result"
                );
            }
        }

        SatelliteState state;

        state.noradId = noradId_;

        state.position = Vector3(
            position[0],
            position[1],
            position[2]
        );

        state.velocity = Vector3(
            velocity[0],
            velocity[1],
            velocity[2]
        );

        state.timestamp = timestamp;

        return state;
    }

    TimeUtils::TimePoint
    SGP4Propagator::getEpoch() const
    {
        return epoch_;
    }

    bool SGP4Propagator::isInitialized() const
    {
        return initialized_;
    }
}
