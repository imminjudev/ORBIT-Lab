
#include "observation/Observer.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <stdexcept>

namespace orbit
{
    Observer::Observer(
        const std::string& name,
        const GeodeticCoordinate& location
    )
        : name_(name),
          location_(location)
    {
        if (name_.empty())
        {
            throw std::invalid_argument(
                "Observer name cannot be empty"
            );
        }

        // 관측자 좌표 유효성 검사
        CoordinateTransform::geodeticToECEF(
            location_
        );
    }

    const std::string&
    Observer::getName() const
    {
        return name_;
    }

    const GeodeticCoordinate&
    Observer::getLocation() const
    {
        return location_;
    }

    Vector3 Observer::getECEFPosition() const
    {
        return CoordinateTransform::geodeticToECEF(
            location_
        );
    }
}
