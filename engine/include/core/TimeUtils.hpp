
#pragma once

#include <chrono>
#include <string>

namespace orbit
{
    class TimeUtils
    {
    public:
        // 시간 자료형 별칭
        using TimePoint =
            std::chrono::system_clock::time_point;

        // 객체 생성 방지
        TimeUtils() = delete;

        // 현재 시각
        static TimePoint now();

        // ISO 8601 형식 파싱
        static TimePoint parseISO8601(
            const std::string& value
        );

        // TLE 기준 시각 변환
        static TimePoint fromTLEEpoch(
            int year,
            double day
        );

        // ISO 8601 문자열 변환
        static std::string toISO8601(
            const TimePoint& time
        );

        // Julian Date 변환
        static double toJulianDate(
            const TimePoint& time
        );

        // 두 시각 사이의 시간 차이 (분)
        static double minutesBetween(
            const TimePoint& start,
            const TimePoint& end
        );

        // 시간 추가 (분)
        static TimePoint addMinutes(
            const TimePoint& time,
            double minutes
        );
    };
}
