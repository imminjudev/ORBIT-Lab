#pragma once

#include <filesystem>

#include "optimization/PerformanceBenchmark.hpp"

namespace orbit
{
    class PerformanceReportExporter
    {
    public:
        static void writeReports(
            const std::filesystem::path& directory,
            const PerformanceBenchmarkResult& result
        );
    };
}