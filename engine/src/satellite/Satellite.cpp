
#include "satellite/Satellite.hpp"

#include <stdexcept>

namespace orbit
{
    Satellite::Satellite(
        int noradId,
        const std::string& name
    )
        : noradId_(noradId),
          name_(name)
    {
        // 잘못된 식별번호 검사
        if (noradId_ <= 0)
        {
            throw std::invalid_argument(
                "Invalid NORAD ID"
            );
        }

        // 빈 위성 이름 검사
        if (name_.empty())
        {
            throw std::invalid_argument(
                "Satellite name cannot be empty"
            );
        }
    }

    int Satellite::getNoradId() const
    {
        return noradId_;
    }

    const std::string& Satellite::getName() const
    {
        return name_;
    }
}
