#include "astronomy/TargetCatalogParser.hpp"

#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace orbit
{
    namespace
    {
        constexpr std::size_t MAX_TARGETS = 10000;

        constexpr std::size_t MAX_LINE_BYTES = 4096;

        std::string trim(const std::string& text)
        {
            const auto first =
                text.find_first_not_of(" \t\r\n");

            if (first == std::string::npos)
            {
                return {};
            }

            const auto last =
                text.find_last_not_of(" \t\r\n");

            return text.substr(
                first,
                last - first + 1
            );
        }

        // ORBIT-Lab 전용 단순 CSV 형식.
        // 따옴표 및 필드 내부 쉼표는 허용하지 않음.
        std::vector<std::string> split(
            const std::string& line
        )
        {
            if (line.find('"') != std::string::npos)
            {
                throw std::invalid_argument(
                    "Quoted CSV fields are not supported"
                );
            }

            std::vector<std::string> fields;

            std::size_t begin = 0;

            while (true)
            {
                const auto end =
                    line.find(',', begin);

                if (end == std::string::npos)
                {
                    fields.push_back(
                        trim(line.substr(begin))
                    );

                    break;
                }

                fields.push_back(
                    trim(
                        line.substr(
                            begin,
                            end - begin
                        )
                    )
                );

                begin = end + 1;
            }

            return fields;
        }

        double number(
            const std::string& text
        )
        {
            // 소수점은 '.'만 사용.
            if (text.empty() ||
                text.find_first_not_of(
                    "0123456789+-.eE"
                ) != std::string::npos)
            {
                throw std::invalid_argument(
                    "Invalid numeric field: " + text
                );
            }

            std::size_t consumed = 0;

            const double value =
                std::stod(text, &consumed);

            if (consumed != text.size() ||
                !std::isfinite(value))
            {
                throw std::invalid_argument(
                    "Invalid numeric field: " + text
                );
            }

            return value;
        }
    }

    TargetCatalog TargetCatalogParser::parse(
        std::istream& input
    )
    {
        std::string line;

        if (!std::getline(input, line))
        {
            throw std::runtime_error(
                "Empty target catalog"
            );
        }

        // UTF-8 BOM 제거.
        if (line.starts_with("\xEF\xBB\xBF"))
        {
            line.erase(0, 3);
        }

        const std::vector<std::string>
            expectedHeader{
                "id",
                "name",
                "type",
                "frame",
                "ra_deg",
                "dec_deg"
            };

        if (line.size() > MAX_LINE_BYTES ||
            split(line) != expectedHeader)
        {
            throw std::invalid_argument(
                "Invalid target catalog header"
            );
        }

        TargetCatalog catalog;

        std::size_t lineNumber = 1;

        while (std::getline(input, line))
        {
            ++lineNumber;

            try
            {
                if (line.size() > MAX_LINE_BYTES)
                {
                    throw std::length_error(
                        "CSV line too long"
                    );
                }

                if (trim(line).empty())
                {
                    continue;
                }

                if (catalog.size() >= MAX_TARGETS)
                {
                    throw std::length_error(
                        "Too many astronomical targets"
                    );
                }

                const auto fields = split(line);

                if (fields.size() != 6)
                {
                    throw std::invalid_argument(
                        "Expected exactly 6 fields"
                    );
                }

                const auto type =
                    AstronomicalTarget::parseType(
                        fields[2]
                    );

                const auto frame =
                    AstronomicalTarget::parseFrame(
                        fields[3]
                    );

                const double ra =
                    number(fields[4]);

                const double dec =
                    number(fields[5]);

                // 카탈로그 입력은 정규화된
                // 적경만 허용하여 단위 오류를 방지.
                if (ra < 0.0 || ra >= 360.0)
                {
                    throw std::invalid_argument(
                        "RA must be in [0, 360)"
                    );
                }

                catalog.add(
                    AstronomicalTarget(
                        fields[0],
                        fields[1],
                        type,
                        frame,
                        {
                            ra,
                            dec,
                            std::abs(dec) != 90.0
                        }
                    )
                );
            }
            catch (const std::exception& error)
            {
                throw std::runtime_error(
                    "Target CSV line " +
                    std::to_string(lineNumber) +
                    ": " + error.what()
                );
            }
        }

        if (input.bad() || !input.eof())
        {
            throw std::runtime_error(
                "Target catalog read failed"
            );
        }

        if (catalog.empty())
        {
            throw std::runtime_error(
                "Target catalog contains no targets"
            );
        }

        return catalog;
    }

    TargetCatalog TargetCatalogParser::loadFromFile(
        const std::string& path
    )
    {
        std::ifstream input(path);

        if (!input)
        {
            throw std::runtime_error(
                "Cannot open target catalog: " + path
            );
        }

        return parse(input);
    }
}