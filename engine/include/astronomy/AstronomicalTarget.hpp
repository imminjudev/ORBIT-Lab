#pragma once

#include <string>

#include "astronomy/CelestialCoordinates.hpp"

namespace orbit
{
    enum class TargetType
    {
        Star,
        Galaxy,
        Nebula,
        OpenCluster,
        GlobularCluster,
        Other
    };

    enum class TargetReferenceFrame
    {
        J2000Mean,
        ICRS
    };

    class AstronomicalTarget
    {
    private:
        std::string id_;
        std::string name_;

        TargetType type_;

        TargetReferenceFrame frame_;

        EquatorialCoordinates coordinates_;

    public:
        AstronomicalTarget(
            const std::string& id,
            const std::string& name,
            TargetType type,
            TargetReferenceFrame frame,
            const EquatorialCoordinates& coordinates
        );

        const std::string& getId() const;

        const std::string& getName() const;

        TargetType getType() const;

        TargetReferenceFrame getReferenceFrame() const;

        const EquatorialCoordinates&
        getCoordinates() const;

        static std::string typeToString(
            TargetType type
        );

        static TargetType parseType(
            const std::string& text
        );

        static std::string frameToString(
            TargetReferenceFrame frame
        );

        static TargetReferenceFrame parseFrame(
            const std::string& text
        );
    };
}