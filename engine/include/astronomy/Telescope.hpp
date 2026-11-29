#pragma once

#include <string>

#include "astronomy/FieldOfView.hpp"

namespace orbit
{
    // 망원경의 기본 광학적 설정과 관측 시야를 관리한다.
    class Telescope
    {
    private:
        std::string id_;
        std::string name_;

        // 주경 또는 유효 구경 (mm)
        double apertureMm_;

        // 초점거리 (mm)
        double focalLengthMm_;

        // 망원경 관측 시야
        FieldOfView fieldOfView_;

        // 광학 설정값 검증
        static void validatePositiveValue(
            double value,
            const std::string& fieldName
        );

        // 문자열 설정값 검증
        static void validateText(
            const std::string& value,
            const std::string& fieldName
        );

    public:
        Telescope(
            const std::string& id,
            const std::string& name,
            double apertureMm,
            double focalLengthMm,
            const FieldOfView& fieldOfView
        );

        const std::string& getId() const noexcept;

        const std::string& getName() const noexcept;

        double getApertureMm() const noexcept;

        double getFocalLengthMm() const noexcept;

        // 초점거리 / 구경
        double getFocalRatio() const noexcept;

        const FieldOfView&
        getFieldOfView() const noexcept;

        // 집광 면적 (mm²)
        // 중앙 차폐 및 광학 손실은 고려하지 않는다.
        double getCollectingAreaMm2() const noexcept;

        // 관측 시야 변경
        void setFieldOfView(
            const FieldOfView& fieldOfView
        );
    };
}