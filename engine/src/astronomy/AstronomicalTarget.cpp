#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    AstronomicalTarget::AstronomicalTarget(
        const std::string& id,
        const std::string& name,
        TargetType type,
        TargetReferenceFrame frame,
        const EquatorialCoordinates& coordinates
    )
        : id_(id),
          name_(name),
          type_(type),
          frame_(frame),
          coordinates_(coordinates)
    {
        if (id_.empty() ||
            id_.size() > 64 ||
            name_.empty() ||
            name_.size() > 256 ||
            name_.find_first_not_of(" \t\r\n") ==
                std::string::npos)
        {
            throw std::invalid_argument(
                "Invalid astronomical target identity"
            );
        }

        for (char c : id_)
        {
            const bool valid =
                (c >= 'A' && c <= 'Z') ||
                (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') ||
                c == '-' || c == '_';

            if (!valid)
            {
                throw std::invalid_argument(
                    "Invalid target ID character"
                );
            }
        }

        if (name_.find_first_of("\r\n") !=
            std::string::npos)
        {
            throw std::invalid_argument(
                "Target name contains newline"
            );
        }

        // Enum 및 좌표 검증.
        typeToString(type_);
        frameToString(frame_);

        CelestialCoordinateTransform
            ::equatorialToUnitVector(coordinates_);

        coordinates_.rightAscensionDeg =
            CelestialCoordinateTransform
                ::normalizeDegrees(
                    coordinates_.rightAscensionDeg
                );

        if (std::abs(coordinates_.declinationDeg) ==
            90.0)
        {
            coordinates_.rightAscensionDeg = 0.0;

            coordinates_.rightAscensionDefined = false;
        }
    }

    const std::string&
    AstronomicalTarget::getId() const
    {
        return id_;
    }

    const std::string&
    AstronomicalTarget::getName() const
    {
        return name_;
    }

    TargetType AstronomicalTarget::getType() const
    {
        return type_;
    }

    TargetReferenceFrame
    AstronomicalTarget::getReferenceFrame() const
    {
        return frame_;
    }

    const EquatorialCoordinates&
    AstronomicalTarget::getCoordinates() const
    {
        return coordinates_;
    }

    std::string AstronomicalTarget::typeToString(
        TargetType type
    )
    {
        switch (type)
        {
            case TargetType::Star:
                return "STAR";

            case TargetType::Galaxy:
                return "GALAXY";

            case TargetType::Nebula:
                return "NEBULA";

            case TargetType::OpenCluster:
                return "OPEN_CLUSTER";

            case TargetType::GlobularCluster:
                return "GLOBULAR_CLUSTER";

            case TargetType::Other:
                return "OTHER";

            default:
                throw std::invalid_argument(
                    "Unknown target type"
                );
        }
    }

    TargetType AstronomicalTarget::parseType(
        const std::string& text
    )
    {
        if (text == "STAR")
            return TargetType::Star;

        if (text == "GALAXY")
            return TargetType::Galaxy;

        if (text == "NEBULA")
            return TargetType::Nebula;

        if (text == "OPEN_CLUSTER")
            return TargetType::OpenCluster;

        if (text == "GLOBULAR_CLUSTER")
            return TargetType::GlobularCluster;

        if (text == "OTHER")
            return TargetType::Other;

        throw std::invalid_argument(
            "Unknown target type: " + text
        );
    }

    std::string AstronomicalTarget::frameToString(
        TargetReferenceFrame frame
    )
    {
        switch (frame)
        {
            case TargetReferenceFrame::J2000Mean:
                return "J2000_MEAN";

            case TargetReferenceFrame::ICRS:
                return "ICRS";

            default:
                throw std::invalid_argument(
                    "Unknown reference frame"
                );
        }
    }

    TargetReferenceFrame AstronomicalTarget::parseFrame(
        const std::string& text
    )
    {
        if (text == "J2000_MEAN")
            return TargetReferenceFrame::J2000Mean;

        if (text == "ICRS")
            return TargetReferenceFrame::ICRS;

        throw std::invalid_argument(
            "Unsupported reference frame: " + text
        );
    }
}