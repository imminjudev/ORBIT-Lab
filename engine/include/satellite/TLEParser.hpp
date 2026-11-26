
#pragma once

#include <string>
#include <vector>

#include "satellite/TLE.hpp"

namespace orbit
{
    class TLEParser
    {
    private:
        // 앞뒤 공백 제거
        static std::string trim(
            const std::string& value
        );

        // 체크섬 검증
        static bool validateChecksum(
            const std::string& line
        );

    public:
        // 하나의 TLE 데이터 파싱
        static TLE parse(
            const std::string& name,
            const std::string& line1,
            const std::string& line2
        );

        // 파일에서 여러 위성 데이터 읽기
        static std::vector<TLE> loadFromFile(
            const std::string& filePath
        );
    };
}
