#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "astronomy/AstronomicalTarget.hpp"

namespace orbit
{
    class TargetCatalog
    {
    private:
        std::vector<AstronomicalTarget> targets_;

        std::unordered_map<
            std::string,
            std::size_t
        > idIndex_;

        static std::string normalizeKey(
            const std::string& text
        );

    public:
        void add(
            const AstronomicalTarget& target
        );

        std::size_t size() const;

        bool empty() const;

        bool contains(
            const std::string& id
        ) const;

        std::optional<AstronomicalTarget> findById(
            const std::string& id
        ) const;

        const AstronomicalTarget& getById(
            const std::string& id
        ) const;

        std::vector<AstronomicalTarget> searchByName(
            const std::string& keyword
        ) const;

        std::vector<AstronomicalTarget> filterByType(
            TargetType type
        ) const;

        const std::vector<AstronomicalTarget>&
        getTargets() const;
    };
}