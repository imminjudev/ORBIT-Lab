
#include "satellite/OMMParser.hpp"

#include <fstream>
#include <unordered_map>
#include <stdexcept>
#include <cmath>

namespace orbit
{
    // 문자열 앞뒤 공백 제거
    std::string OMMParser::trim(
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

    // CSV 문자열 분리
    std::vector<std::string> OMMParser::splitCSV(
        const std::string& line
    )
    {
        std::vector<std::string> fields;

        std::string current;
        bool inQuotes = false;

        for (std::size_t i = 0; i < line.size(); ++i)
        {
            char ch = line[i];

            if (ch == '"')
            {
                // 연속된 큰따옴표 처리
                if (inQuotes &&
                    i + 1 < line.size() &&
                    line[i + 1] == '"')
                {
                    current += '"';
                    ++i;
                }
                else
                {
                    inQuotes = !inQuotes;
                }
            }
            else if (ch == ',' && !inQuotes)
            {
                fields.push_back(trim(current));
                current.clear();
            }
            else
            {
                current += ch;
            }
        }

        if (inQuotes)
        {
            throw std::runtime_error(
                "Unclosed CSV quote"
            );
        }

        fields.push_back(trim(current));

        return fields;
    }

    // OMM 기반 CSV 파일 읽기
    std::vector<OMM> OMMParser::loadFromFile(
        const std::string& filePath
    )
    {
        std::ifstream file(filePath);

        if (!file.is_open())
        {
            throw std::runtime_error(
                "Cannot open OMM file: " + filePath
            );
        }

        std::string header;

        if (!std::getline(file, header))
        {
            throw std::runtime_error(
                "Empty OMM file"
            );
        }

        // UTF-8 BOM 제거
        if (header.starts_with("\xEF\xBB\xBF"))
        {
            header.erase(0, 3);
        }

        const auto columns = splitCSV(header);

        // 필드 이름과 인덱스 연결
        std::unordered_map<
            std::string, std::size_t
        > columnMap;

        for (std::size_t i = 0;
             i < columns.size(); ++i)
        {
            columnMap[columns[i]] = i;
        }

        std::vector<OMM> records;
        std::string line;

        for (; std::getline(file, line);)
        {
            if (trim(line).empty())
            {
                continue;
            }

            const auto fields = splitCSV(line);

            if (fields.size() != columns.size())
            {
                throw std::runtime_error(
                    "Invalid CSV column count"
                );
            }

            // 필드 이름으로 데이터 검색
            auto getField =
                [&](const std::string& key)
                -> std::string
            {
                const auto it = columnMap.find(key);

                if (it == columnMap.end())
                {
                    throw std::runtime_error(
                        "Missing OMM field: " + key
                    );
                }

                return fields.at(it->second);
            };

            // 부동소수점 변환 및 검증
            auto getDouble =
                [&](const std::string& key)
                -> double
            {
                const auto value = getField(key);

                std::size_t parsed = 0;
                double number = std::stod(value, &parsed);

                if (parsed != value.size() ||
                    !std::isfinite(number))
                {
                    throw std::runtime_error(
                        "Invalid numeric field: " + key
                    );
                }

                return number;
            };

            // 정수 변환 및 검증
            auto getInt =
                [&](const std::string& key)
                -> int
            {
                const auto value = getField(key);

                std::size_t parsed = 0;
                int number = std::stoi(value, &parsed);

                if (parsed != value.size())
                {
                    throw std::runtime_error(
                        "Invalid integer field: " + key
                    );
                }

                return number;
            };

            OMM omm;

            // 위성 식별 정보
            omm.name = getField("OBJECT_NAME");
            omm.objectId = getField("OBJECT_ID");
            omm.noradId = getInt("NORAD_CAT_ID");

            omm.epoch = getField("EPOCH");

            // 궤도 요소
            omm.inclination =
                getDouble("INCLINATION");

            omm.raan =
                getDouble("RA_OF_ASC_NODE");

            omm.eccentricity =
                getDouble("ECCENTRICITY");

            omm.argumentOfPerigee =
                getDouble("ARG_OF_PERICENTER");

            omm.meanAnomaly =
                getDouble("MEAN_ANOMALY");

            omm.meanMotion =
                getDouble("MEAN_MOTION");

            // SGP4 관련 데이터
            omm.bstar =
                getDouble("BSTAR");

            omm.meanMotionDot =
                getDouble("MEAN_MOTION_DOT");

            omm.meanMotionDDot =
                getDouble("MEAN_MOTION_DDOT");

            omm.revolutionNumber =
                getInt("REV_AT_EPOCH");

            omm.ephemerisType =
                getInt("EPHEMERIS_TYPE");

            // 기본 데이터 유효성 검사
            if (omm.noradId <= 0 ||
                omm.epoch.empty() ||
                omm.eccentricity < 0.0 ||
                omm.eccentricity >= 1.0 ||
                omm.meanMotion <= 0.0 ||
                omm.inclination < 0.0 ||
                omm.inclination > 180.0)
            {
                throw std::runtime_error(
                    "Invalid orbital elements"
                );
            }

            records.push_back(omm);
        }

        if (records.empty())
        {
            throw std::runtime_error(
                "No OMM records found"
            );
        }

        return records;
    }
}
