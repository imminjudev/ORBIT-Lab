#include "astronomy/FieldOfView.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit {

FieldOfView::FieldOfView(
    FOVShape shape,
    double widthDeg,
    double heightDeg
)
    : shape_(shape),
      widthDeg_(widthDeg),
      heightDeg_(heightDeg)
{
    validateAngle(widthDeg_);
    validateAngle(heightDeg_);
}

void FieldOfView::validateAngle(double angleDeg)
{
    // NaN 및 양수/음수 무한대 검사
    if (!std::isfinite(angleDeg)) {
        throw std::invalid_argument(
            "Field of view angle must be finite."
        );
    }

    // 전체 시야각은 0도 초과,
    // 180도 미만이어야 한다.
    if (angleDeg <= 0.0 || angleDeg >= 180.0) {
        throw std::invalid_argument(
            "Field of view angle must be "
            "greater than 0 and less than 180 degrees."
        );
    }

    // 극단적으로 작은 값에서 반각이
    // 0으로 언더플로하는 경우 방지
    if (angleDeg / 2.0 == 0.0) {
        throw std::invalid_argument(
            "Field of view half-angle is too small."
        );
    }
}

FieldOfView FieldOfView::circular(double diameterDeg)
{
    // 원형 시야는 가로와 세로의 전체 각도가 동일
    return FieldOfView(
        FOVShape::Circular,
        diameterDeg,
        diameterDeg
    );
}

FieldOfView FieldOfView::rectangular(
    double widthDeg,
    double heightDeg
)
{
    return FieldOfView(
        FOVShape::Rectangular,
        widthDeg,
        heightDeg
    );
}

FOVShape FieldOfView::getShape() const noexcept
{
    return shape_;
}

double FieldOfView::getWidthDeg() const noexcept
{
    return widthDeg_;
}

double FieldOfView::getHeightDeg() const noexcept
{
    return heightDeg_;
}

double FieldOfView::getHalfWidthDeg() const noexcept
{
    return widthDeg_ / 2.0;
}

double FieldOfView::getHalfHeightDeg() const noexcept
{
    return heightDeg_ / 2.0;
}

double FieldOfView::getDiameterDeg() const
{
    if (!isCircular()) {
        throw std::logic_error(
            "Diameter is only defined "
            "for circular field of view."
        );
    }

    return widthDeg_;
}

double FieldOfView::getRadiusDeg() const
{
    if (!isCircular()) {
        throw std::logic_error(
            "Radius is only defined "
            "for circular field of view."
        );
    }

    return widthDeg_ / 2.0;
}

bool FieldOfView::isCircular() const noexcept
{
    return shape_ == FOVShape::Circular;
}

bool FieldOfView::isRectangular() const noexcept
{
    return shape_ == FOVShape::Rectangular;
}

} // namespace orbit