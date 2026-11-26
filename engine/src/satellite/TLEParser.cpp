
#include "satellite/TLEParser.hpp"

#include <fstream>
#include <stdexcept>

namespace orbit
{
    // 문자열 앞뒤 공백 제거
    std::string TLEParser::trim(
        const std::string& value
    )
    {
        const auto start =
            value.find_first_not_of(" \t\r\n");

        if (start == std::string::npos)
        {
            return "";
        }

        const auto end =
            value.find_last_not_of(" \t\r\n");

        return value.substr(start, end - start + 1);
    }

    // TLE 체크섬 검사
    bool TLEParser::validateChecksum(
        const std::string& line
    )
    {
        if (line.size() != 69)
        {
            return false;
        }

        int sum = 0;

        for (std::size_t i = 0; i < 68; ++i)
        {
            char ch = line[i];

            if (ch >= '0' && ch <= '9')
            {
                sum += ch - '0';
            }
            else if (ch == '-')
            {
                sum += 1;
            }
        }

        if (line[68] < '0' || line[68] > '9')
        {
            return false;
        }

        return (sum % 10) == (line[68] - '0');
    }

    // TLE 파싱
    TLE TLEParser::parse(
        const std::string& name,
        const std::string& line1,
        const std::string& line2
    )
    {
        // 데이터 길이 검증
        if (line1.size() != 69 ||
            line2.size() != 69)
        {
            throw std::invalid_argument(
                "Invalid TLE line length"
            );
        }

        // 줄 번호 검증
        if (line1[0] != '1' || line2[0] != '2')
        {
            throw std::invalid_argument(
                "Invalid TLE line number"
            );
        }

        // 체크섬 검증
        if (!validateChecksum(line1) ||
            !validateChecksum(line2))
        {
            throw std::invalid_argument(
                "Invalid TLE checksum"
            );
        }

        TLE tle;

        tle.name = trim(name);
        tle.line1 = line1;
        tle.line2 = line2;

        // NORAD 식별번호
        tle.noradId = std::stoi(line1.substr(2, 5));

        int secondNoradId =
            std::stoi(line2.substr(2, 5));

        if (tle.noradId <= 0 ||
            tle.noradId != secondNoradId)
        {
            throw std::invalid_argument(
                "NORAD ID mismatch or invalid ID"
            );
        }

        // 기준 연도
        int year = std::stoi(line1.substr(18, 2));

        tle.epochYear =
            (year >= 57) ? 1900 + year : 2000 + year;

        // 기준 연도의 날짜
        tle.epochDay =
            std::stod(line1.substr(20, 12));

        // 궤도 경사각
        tle.inclination =
            std::stod(line2.substr(8, 8));

        // 승교점 적경
        tle.raan =
            std::stod(line2.substr(17, 8));

        // 이심률: 소수점이 생략되어 있음
        tle.eccentricity =
            std::stod("0." + line2.substr(26, 7));

        // 근지점 인수
        tle.argumentOfPerigee =
            std::stod(line2.substr(34, 8));

        // 평균 근점이각
        tle.meanAnomaly =
            std::stod(line2.substr(43, 8));

        // 평균 운동
        tle.meanMotion =
            std::stod(line2.substr(52, 11));

        // 공전 번호
        tle.revolutionNumber =
            std::stoi(line2.substr(63, 5));

        return tle;
    }

    // TLE 파일 읽기
    std::vector<TLE> TLEParser::loadFromFile(
        const std::string& filePath
    )
    {
        std::ifstream file(filePath);

        if (!file.is_open())
        {
            throw std::runtime_error(
                "Cannot open TLE file: " + filePath
            );
        }

        std::vector<TLE> satellites;

        std::string name;
        std::string line1;
        std::string line2;

        for (; std::getline(file, name);)
        {
            name = trim(name);

            if (name.empty())
            {
                continue;
            }

            if (!std::getline(file, line1) ||
                !std::getline(file, line2))
            {
                throw std::runtime_error(
                    "Incomplete TLE record"
                );
            }

            // CRLF 호환 처리
            if (!line1.empty() && line1.back() == '\r')
            {
                line1.pop_back();
            }

            if (!line2.empty() && line2.back() == '\r')
            {
                line2.pop_back();
            }

            satellites.push_back(
                parse(name, line1, line2)
            );
        }

        return satellites;
    }
}
