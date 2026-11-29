#pragma once

#include "astronomy/CelestialCoordinateTransform.hpp"

namespace orbit
{
    struct PrecessionAngles
    {
        double zetaArcsec{0.0};
        double zArcsec{0.0};
        double thetaArcsec{0.0};
    };

    class PrecessionCalculator
    {
    public:
        static constexpr double J2000_JD =
            2451545.0;

        static PrecessionAngles calculateAngles(
            double julianDate
        );

        static EquatorialCoordinates j2000ToDate(
            const EquatorialCoordinates& coordinates,
            double julianDate
        );

        static EquatorialCoordinates dateToJ2000(
            const EquatorialCoordinates& coordinates,
            double julianDate
        );

        static EquatorialCoordinates j2000ToDate(
            const EquatorialCoordinates& coordinates,
            const TimeUtils::TimePoint& time
        );

        static EquatorialCoordinates dateToJ2000(
            const EquatorialCoordinates& coordinates,
            const TimeUtils::TimePoint& time
        );
    };
}