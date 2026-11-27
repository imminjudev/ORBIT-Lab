#pragma once

#include <filesystem>

#include "conjunction/ConjunctionRisk.hpp"

namespace orbit
{
    class ConjunctionReportExporter
    {
    public:
        ConjunctionReportExporter() = delete;

        static void writeReports(
            const std::filesystem::path& directory,
            const CatalogConjunctionResult& catalog,
            const ConjunctionRiskReport& report
        );
    };
}