
#pragma once

#include <string>
#include <vector>

#include "satellite/OMM.hpp"

namespace orbit
{
    class OMMParser
    {
    private:
        // CSV 문자열 분리
        static std::vector<std::string> splitCSV(
            const std::string& line
        );

        // 앞뒤 공백 제거
        static std::string trim(
            const std::string& value
        );

    public:
        // CSV 파일에서 OMM 데이터 읽기
        static std::vector<OMM> loadFromFile(
            const std::string& filePath
        );
    };
}
