#pragma once

#include <string>
#include <stdexcept>

#include "astronomy/ObservationOptimizationConfig.hpp"

namespace orbit
{
    enum class AstronomyReportFormat
    {
        CSV,
        JSON
    };

    struct AstronomyReportConfig
    {
        // 보고서 스키마 버전
        static constexpr const char* SCHEMA_VERSION = "1.0.0";

        // 보고서 식별 정보
        std::string reportId{"ASTRONOMY-REPORT-001"};

        std::string reportName{
            "Astronomy Interference Analysis"
        };

        // 기존 관측 최적화 설정
        ObservationOptimizationConfig optimizationConfig;

        // 상세 데이터 출력 설정
        bool includeSatelliteStatistics{true};

        bool includeExposureStatistics{true};

        bool includeCrossingEvents{true};

        bool includeInterferenceIntervals{true};

        bool includeOptimizationCandidates{true};

        bool includeRecommendedSchedule{true};

        bool includeQualityWarnings{true};

        // JSON 들여쓰기 설정
        bool prettyPrintJSON{true};

        // 수치 출력 정밀도
        int numericPrecision{10};

        void validate() const
        {
            if (
                reportId.find_first_not_of(" \t\r\n") ==
                    std::string::npos
            )
            {
                throw std::invalid_argument(
                    "Report ID must not be empty."
                );
            }

            if (
                reportName.find_first_not_of(" \t\r\n") ==
                    std::string::npos
            )
            {
                throw std::invalid_argument(
                    "Report name must not be empty."
                );
            }

            if (numericPrecision < 1 ||
                numericPrecision > 17)
            {
                throw std::invalid_argument(
                    "Numeric precision must be between 1 and 17."
                );
            }

            optimizationConfig.validate();
        }

        static const char* formatToString(
            AstronomyReportFormat format
        ) noexcept
        {
            switch (format)
            {
            case AstronomyReportFormat::CSV:
                return "CSV";

            case AstronomyReportFormat::JSON:
                return "JSON";
            }

            return "Unknown";
        }
    };
}