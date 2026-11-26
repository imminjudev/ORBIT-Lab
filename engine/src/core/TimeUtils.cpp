
#include "core/TimeUtils.hpp"

#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <cmath>
#include <regex>

namespace orbit
{
    // 현재 시각 반환
    TimeUtils::TimePoint TimeUtils::now()
    {
        return std::chrono::system_clock::now();
    }

    // ISO 8601 문자열 파싱
    TimeUtils::TimePoint TimeUtils::parseISO8601(
        const std::string& value
    )
    {
        using namespace std::chrono;

        // YYYY-MM-DDTHH:MM:SS.ssssss 형식
        static const std::regex pattern(
            R"(^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2}):(\d{2})(?:\.(\d{1,9}))?Z?$)"
        );

        std::smatch match;

        if (!std::regex_match(value, match, pattern))
        {
            throw std::invalid_argument(
                "Invalid ISO 8601 format: " + value
            );
        }

        int y = std::stoi(match[1].str());
        int m = std::stoi(match[2].str());
        int d = std::stoi(match[3].str());

        int h = std::stoi(match[4].str());
        int min = std::stoi(match[5].str());
        int s = std::stoi(match[6].str());

        const year_month_day date{
            year{y},
            month{static_cast<unsigned>(m)},
            day{static_cast<unsigned>(d)}
        };

        if (y < 1900 || y > 2100 ||
            !date.ok() ||
            h > 23 ||
            min > 59 ||
            s > 59)
        {
            throw std::invalid_argument(
                "Invalid calendar date or time"
            );
        }

        // 소수점 이하 초를 나노초로 변환
        long long fraction = 0;

        if (match[7].matched)
        {
            std::string digits = match[7].str();

            digits.resize(9, '0');

            fraction = std::stoll(digits);
        }

        // UTC 시간 생성
        const auto result =
            sys_days{date}
            + hours{h}
            + minutes{min}
            + seconds{s}
            + nanoseconds{fraction};

        return time_point_cast<
            TimePoint::duration
        >(result);
    }

    // TLE Epoch 변환
    TimeUtils::TimePoint TimeUtils::fromTLEEpoch(
        int yearValue,
        double dayValue
    )
    {
        using namespace std::chrono;

        if (yearValue < 1900 || yearValue > 2100)
        {
            throw std::invalid_argument(
                "Invalid TLE epoch year"
            );
        }

        const year y{yearValue};

        int maxDays = y.is_leap() ? 366 : 365;

        if (!std::isfinite(dayValue) ||
            dayValue < 1.0 ||
            dayValue >= maxDays + 1.0)
        {
            throw std::invalid_argument(
                "Invalid TLE epoch day"
            );
        }

        const sys_days firstDay{
            y / January / 1
        };

        // TLE는 1월 1일을 day 1로 사용
        const duration<double> elapsed{
            (dayValue - 1.0) * 86400.0
        };

        return time_point_cast<TimePoint::duration>(
            firstDay
        ) + duration_cast<TimePoint::duration>(
            elapsed
        );
    }

    // ISO 8601 문자열 변환
    std::string TimeUtils::toISO8601(
        const TimePoint& time
    )
    {
        using namespace std::chrono;

        const auto wholeDay = floor<days>(time);

        const year_month_day date{wholeDay};

        const hh_mm_ss clock{
            floor<microseconds>(time) - wholeDay
        };

        std::ostringstream out;

        out << std::setfill('0')
            << std::setw(4)
            << static_cast<int>(date.year())
            << "-"
            << std::setw(2)
            << static_cast<unsigned>(date.month())
            << "-"
            << std::setw(2)
            << static_cast<unsigned>(date.day())
            << "T"
            << std::setw(2)
            << clock.hours().count()
            << ":"
            << std::setw(2)
            << clock.minutes().count()
            << ":"
            << std::setw(2)
            << clock.seconds().count()
            << "."
            << std::setw(6)
            << clock.subseconds().count()
            << "Z";

        return out.str();
    }

    // Julian Date 변환
    double TimeUtils::toJulianDate(
        const TimePoint& time
    )
    {
        using namespace std::chrono;

        const duration<double> secondsSinceEpoch =
            time.time_since_epoch();

        constexpr double UNIX_EPOCH_JD = 2440587.5;
        constexpr double SECONDS_PER_DAY = 86400.0;

        return UNIX_EPOCH_JD
            + secondsSinceEpoch.count()
            / SECONDS_PER_DAY;
    }

    // 두 시각 사이의 시간 차이
    double TimeUtils::minutesBetween(
        const TimePoint& start,
        const TimePoint& end
    )
    {
        const std::chrono::duration<
            double, std::ratio<60>
        > elapsed = end - start;

        return elapsed.count();
    }

    // 특정 시각에 분 단위 시간 추가
    TimeUtils::TimePoint TimeUtils::addMinutes(
        const TimePoint& time,
        double minutes
    )
    {
        if (!std::isfinite(minutes) ||
            std::abs(minutes) > 5259600.0)
        {
            throw std::invalid_argument(
                "Invalid minutes or unsupported time interval"
            );
        }

        const std::chrono::duration<
            double, std::ratio<60>
        > elapsed{minutes};

        return time + std::chrono::duration_cast<
            TimePoint::duration
        >(elapsed);
    }
}
