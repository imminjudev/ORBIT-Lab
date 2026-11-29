#pragma once

#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/PrecessionCalculator.hpp"

namespace orbit
{
    struct TargetVisibilityConfig
    {
        double minimumAltitudeDeg{20.0};
    };

    struct TargetVisibilityResult
    {
        std::string targetId;
        std::string targetName;

        TimeUtils::TimePoint timestamp{};

        TargetReferenceFrame referenceFrame{
            TargetReferenceFrame::J2000Mean
        };

        EquatorialCoordinates catalogCoordinates;

        EquatorialCoordinates meanOfDateCoordinates;

        HorizontalCoordinates horizontal;

        SiderealTime sidereal;

        double precessionShiftDeg{0.0};

        double minimumAltitudeDeg{0.0};

        bool usedICRSApproximation{false};

        bool aboveHorizon{false};

        bool meetsMinimumAltitude{false};

        bool isEligible() const;
    };

    class TargetVisibilityAnalyzer
    {
    private:
        TargetVisibilityConfig config_;

    public:
        explicit TargetVisibilityAnalyzer(
            const TargetVisibilityConfig& config = {}
        );

        const TargetVisibilityConfig&
        getConfig() const;

        TargetVisibilityResult analyze(
            const AstronomicalTarget& target,
            double latitudeDeg,
            double longitudeDeg,
            const TimeUtils::TimePoint& time
        ) const;
    };
}