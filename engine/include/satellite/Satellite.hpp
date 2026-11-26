
#pragma once

#include <string>

namespace orbit
{
    class Satellite
    {
    private:
        int noradId_;
        std::string name_;

    public:
        // 생성자
        Satellite(int noradId, const std::string& name);

        // Getter
        int getNoradId() const;
        const std::string& getName() const;
    };
}
