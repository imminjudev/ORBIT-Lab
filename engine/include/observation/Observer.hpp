
#pragma once

#include <string>

#include "core/Vector3.hpp"
#include "coordinates/GeodeticCoordinate.hpp"

namespace orbit
{
    class Observer
    {
    private:
        std::string name_;

        GeodeticCoordinate location_;

    public:
        Observer(
            const std::string& name,
            const GeodeticCoordinate& location
        );

        const std::string& getName() const;

        const GeodeticCoordinate&
        getLocation() const;

        Vector3 getECEFPosition() const;
    };
}
