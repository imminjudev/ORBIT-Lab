
#include "core/Vector3.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    // 기본 생성자
    Vector3::Vector3()
        : x_(0.0), y_(0.0), z_(0.0)
    {
    }

    // 매개변수가 있는 생성자
    Vector3::Vector3(double x, double y, double z)
        : x_(x), y_(y), z_(z)
    {
    }

    // Getter
    double Vector3::getX() const
    {
        return x_;
    }

    double Vector3::getY() const
    {
        return y_;
    }

    double Vector3::getZ() const
    {
        return z_;
    }

    // 벡터 덧셈
    Vector3 Vector3::operator+(const Vector3& other) const
    {
        return Vector3(
            x_ + other.x_,
            y_ + other.y_,
            z_ + other.z_
        );
    }

    // 벡터 뺄셈
    Vector3 Vector3::operator-(const Vector3& other) const
    {
        return Vector3(
            x_ - other.x_,
            y_ - other.y_,
            z_ - other.z_
        );
    }

    // 스칼라 곱셈
    Vector3 Vector3::operator*(double scalar) const
    {
        return Vector3(
            x_ * scalar,
            y_ * scalar,
            z_ * scalar
        );
    }

    // 스칼라 나눗셈
    Vector3 Vector3::operator/(double scalar) const
    {
        if (scalar == 0.0)
        {
            throw std::invalid_argument("Division by zero");
        }

        return Vector3(
            x_ / scalar,
            y_ / scalar,
            z_ / scalar
        );
    }

    // 벡터의 크기
    double Vector3::magnitude() const
    {
        return std::sqrt(
            x_ * x_ +
            y_ * y_ +
            z_ * z_
        );
    }

    // 내적
    double Vector3::dot(const Vector3& other) const
    {
        return x_ * other.x_
             + y_ * other.y_
             + z_ * other.z_;
    }

    // 외적
    Vector3 Vector3::cross(const Vector3& other) const
    {
        return Vector3(
            y_ * other.z_ - z_ * other.y_,
            z_ * other.x_ - x_ * other.z_,
            x_ * other.y_ - y_ * other.x_
        );
    }

    // 정규화
    Vector3 Vector3::normalized() const
    {
        double length = magnitude();

        if (length == 0.0)
        {
            throw std::domain_error(
                "Cannot normalize a zero vector"
            );
        }

        return *this / length;
    }

    // 두 벡터 사이의 거리
    double Vector3::distanceTo(const Vector3& other) const
    {
        return (*this - other).magnitude();
    }
}
