#pragma once

namespace orbit
{
    class Vector3
    {
    private:
        double x_;
        double y_;
        double z_;

    public:
        // 생성자
        Vector3();
        Vector3(double x, double y, double z);

        // Getter
        double getX() const;
        double getY() const;
        double getZ() const;

        // 벡터 연산
        Vector3 operator+(const Vector3& other) const;
        Vector3 operator-(const Vector3& other) const;

        // 스칼라 연산
        Vector3 operator*(double scalar) const;
        Vector3 operator/(double scalar) const;

        // 벡터 크기
        double magnitude() const;

        // 내적과 외적
        double dot(const Vector3& other) const;
        Vector3 cross(const Vector3& other) const;

        // 정규화
        Vector3 normalized() const;

        // 두 벡터 사이의 거리
        double distanceTo(const Vector3& other) const;
    };
}