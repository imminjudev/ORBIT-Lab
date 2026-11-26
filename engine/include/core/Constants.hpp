
#pragma once

#include <numbers>

namespace orbit::constants
{
    // Mathematical constants
    inline constexpr double PI =
        std::numbers::pi_v<double>;

    inline constexpr double TWO_PI =
        2.0 * PI;

    inline constexpr double DEG_TO_RAD =
        PI / 180.0;

    inline constexpr double RAD_TO_DEG =
        180.0 / PI;

    // WGS84 Earth model (km)
    inline constexpr double WGS84_A =
        6378.137;

    inline constexpr double WGS84_F =
        1.0 / 298.257223563;

    inline constexpr double WGS84_B =
        WGS84_A * (1.0 - WGS84_F);

    inline constexpr double WGS84_E2 =
        WGS84_F * (2.0 - WGS84_F);

    // Earth rotation rate (rad/s)
    inline constexpr double EARTH_ROTATION_RATE =
        7.29211514670698e-5;

    // Time constants
    inline constexpr double SECONDS_PER_DAY =
        86400.0;

    inline constexpr double MINUTES_PER_DAY =
        1440.0;
}
