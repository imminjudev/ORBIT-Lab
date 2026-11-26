
#pragma once

namespace orbit
{
    struct GeodeticCoordinate
    {
        // Latitude (degrees)
        double latitude{0.0};

        // Longitude (degrees)
        double longitude{0.0};

        // Height above WGS84 ellipsoid (km)
        double altitude{0.0};
    };
}
