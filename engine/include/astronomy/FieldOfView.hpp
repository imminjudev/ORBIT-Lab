#pragma once

namespace orbit {

// 망원경 관측 시야의 형태
enum class FOVShape {
    Circular,
    Rectangular
};

// 망원경 관측 시야의 형태와 각도 정보를 관리하는 클래스
class FieldOfView {
public:
    // 원형 시야 생성
    // diameterDeg: 전체 지름 각도(degree)
    static FieldOfView circular(double diameterDeg);

    // 직사각형 시야 생성
    // widthDeg: 전체 가로 시야각
    // heightDeg: 전체 세로 시야각
    static FieldOfView rectangular(
        double widthDeg,
        double heightDeg
    );

    // 시야 형태 반환
    FOVShape getShape() const noexcept;

    // 전체 가로 및 세로 시야각 반환
    double getWidthDeg() const noexcept;
    double getHeightDeg() const noexcept;

    // 가로 및 세로 반각 반환
    double getHalfWidthDeg() const noexcept;
    double getHalfHeightDeg() const noexcept;

    // 원형 시야의 전체 지름 및 반경 반환
    double getDiameterDeg() const;
    double getRadiusDeg() const;

    // 시야 형태 확인
    bool isCircular() const noexcept;
    bool isRectangular() const noexcept;

private:
    FOVShape shape_;

    // 모든 각도는 degree 단위로 저장
    double widthDeg_;
    double heightDeg_;

    // 잘못된 시야 객체 생성을 방지하기 위한
    // private 생성자
    FieldOfView(
        FOVShape shape,
        double widthDeg,
        double heightDeg
    );

    // 시야각 유효성 검사
    static void validateAngle(double angleDeg);
};

} // namespace orbit