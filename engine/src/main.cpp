
#include <iostream>
#include <iomanip>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"

using orbit::TimeUtils;
using orbit::OMMParser;

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(8);

        // 현재 UTC 시각
        const auto now = TimeUtils::now();

        std::cout << "[TEST] TimeUtils\n\n";

        std::cout << "Current UTC: "
                  << TimeUtils::toISO8601(now)
                  << "\n";

        std::cout << "Current Julian Date: "
                  << TimeUtils::toJulianDate(now)
                  << "\n\n";

        // J2000 기준 시각 검증
        const auto j2000 =
            TimeUtils::parseISO8601(
                "2000-01-01T12:00:00"
            );

        std::cout << "[J2000 TEST]\n";

        std::cout << "UTC: "
                  << TimeUtils::toISO8601(j2000)
                  << "\n";

        std::cout << "Julian Date: "
                  << TimeUtils::toJulianDate(j2000)
                  << "\n\n";

        // TLE Epoch 검증
        const auto tleEpoch =
            TimeUtils::fromTLEEpoch(
                1997,
                320.90946019
            );

        std::cout << "[TLE EPOCH TEST]\n";

        std::cout << "UTC: "
                  << TimeUtils::toISO8601(tleEpoch)
                  << "\n\n";

        // 실제 ISS 데이터 읽기
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        // OMM Epoch 변환
        const auto epoch =
            TimeUtils::parseISO8601(iss.epoch);

        // 기준 시각으로부터 60분 후
        const auto target =
            TimeUtils::addMinutes(epoch, 60.0);

        std::cout << "[ISS EPOCH TEST]\n";

        std::cout << "Satellite: "
                  << iss.name << "\n";

        std::cout << "Epoch: "
                  << TimeUtils::toISO8601(epoch)
                  << "\n";

        std::cout << "Epoch Julian Date: "
                  << TimeUtils::toJulianDate(epoch)
                  << "\n";

        std::cout << "Target: "
                  << TimeUtils::toISO8601(target)
                  << "\n";

        std::cout << "Minutes Since Epoch: "
                  << TimeUtils::minutesBetween(
                         epoch, target
                     )
                  << " min\n";

        std::cout << "Data Age: "
                  << TimeUtils::minutesBetween(
                         epoch, now
                     )
                  << " min\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
