#pragma once

#include <ostream>
#include <string>
#include <filesystem>

#include "astronomy/AstronomyInterferenceReport.hpp"

namespace orbit
{
    class AstronomyJSONReportExporter
    {
    public:
        // JSON 스트림 출력
        static void write(
            const AstronomyInterferenceReport& report,
            std::ostream& output
        );

        // JSON 문자열 생성
        static std::string toJSON(
            const AstronomyInterferenceReport& report
        );

        // JSON 파일 저장
        static void exportToFile(
            const AstronomyInterferenceReport& report,
            const std::filesystem::path& path
        );
    };
}