#include "astronomy/TargetCatalog.hpp"

#include <stdexcept>

namespace orbit
{
    std::string TargetCatalog::normalizeKey(
        const std::string& text
    )
    {
        std::string result = text;

        // ASCII 영문 대소문자 통일.
        for (char& c : result)
        {
            if (c >= 'a' && c <= 'z')
            {
                c = static_cast<char>(
                    c - 'a' + 'A'
                );
            }
        }

        return result;
    }

    void TargetCatalog::add(
        const AstronomicalTarget& target
    )
    {
        const auto key =
            normalizeKey(target.getId());

        if (idIndex_.contains(key))
        {
            throw std::invalid_argument(
                "Duplicate target ID: " +
                target.getId()
            );
        }

        const auto index = targets_.size();

        targets_.push_back(target);

        try
        {
            idIndex_.emplace(key, index);
        }
        catch (...)
        {
            targets_.pop_back();
            throw;
        }
    }

    std::size_t TargetCatalog::size() const
    {
        return targets_.size();
    }

    bool TargetCatalog::empty() const
    {
        return targets_.empty();
    }

    bool TargetCatalog::contains(
        const std::string& id
    ) const
    {
        return idIndex_.contains(
            normalizeKey(id)
        );
    }

    std::optional<AstronomicalTarget>
    TargetCatalog::findById(
        const std::string& id
    ) const
    {
        const auto found =
            idIndex_.find(normalizeKey(id));

        if (found == idIndex_.end())
        {
            return std::nullopt;
        }

        return targets_.at(found->second);
    }

    const AstronomicalTarget&
    TargetCatalog::getById(
        const std::string& id
    ) const
    {
        const auto found =
            idIndex_.find(normalizeKey(id));

        if (found == idIndex_.end())
        {
            throw std::out_of_range(
                "Target not found: " + id
            );
        }

        return targets_.at(found->second);
    }

    std::vector<AstronomicalTarget>
    TargetCatalog::searchByName(
        const std::string& keyword
    ) const
    {
        if (keyword.empty())
        {
            throw std::invalid_argument(
                "Empty search keyword"
            );
        }

        const auto key = normalizeKey(keyword);

        std::vector<AstronomicalTarget> results;

        for (const auto& target : targets_)
        {
            if (normalizeKey(target.getName())
                    .find(key) != std::string::npos)
            {
                results.push_back(target);
            }
        }

        return results;
    }

    std::vector<AstronomicalTarget>
    TargetCatalog::filterByType(
        TargetType type
    ) const
    {
        AstronomicalTarget::typeToString(type);

        std::vector<AstronomicalTarget> results;

        for (const auto& target : targets_)
        {
            if (target.getType() == type)
            {
                results.push_back(target);
            }
        }

        return results;
    }

    const std::vector<AstronomicalTarget>&
    TargetCatalog::getTargets() const
    {
        return targets_;
    }
}