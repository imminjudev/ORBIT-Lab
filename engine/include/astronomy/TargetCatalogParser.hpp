#pragma once

#include <istream>
#include <string>

#include "astronomy/TargetCatalog.hpp"

namespace orbit
{
    class TargetCatalogParser
    {
    public:
        static TargetCatalog parse(
            std::istream& input
        );

        static TargetCatalog loadFromFile(
            const std::string& path
        );
    };
}