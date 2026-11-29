#include "astronomy/Telescope.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    // ====================================
    // 1. 생성자
    // ====================================

    Telescope::Telescope(
        const std::string& id,
        const std::string& name,
        double apertureMm,
        double focalLengthMm,
        const FieldOfView& fieldOfView
    )
        : id_(id),
          name_(name),
          apertureMm_(apertureMm),
          focalLengthMm_(focalLengthMm),
          fieldOfView_(fieldOfView)
    {
        validateText(id_, "Telescope ID");
        validateText(name_, "Telescope name");

        validatePositiveValue(
            apertureMm_,
            "Aperture"
        );

        validatePositiveValue(
            focalLengthMm_,
            "Focal length"
        );

        validatePositiveValue(
            getFocalRatio(),
            "Focal ratio"
        );

        validatePositiveValue(
            getCollectingAreaMm2(),
            "Collecting area"
        );
    }

    // ====================================
    // 2. 유효성 검사
    // ====================================

    void Telescope::validatePositiveValue(
        double value,
        const std::string& fieldName
    )
    {
        if (!std::isfinite(value) || value <= 0.0)
        {
            throw std::invalid_argument(
                fieldName +
                " must be finite and greater than zero."
            );
        }
    }

    void Telescope::validateText(
        const std::string& value,
        const std::string& fieldName
    )
    {
        if (
            value.empty() ||
            value.find_first_not_of(" \t\r\n\f\v") ==
                std::string::npos
        )
        {
            throw std::invalid_argument(
                fieldName + " must not be empty."
            );
        }
    }

    // ====================================
    // 3. 기본 Getter
    // ====================================

    const std::string&
    Telescope::getId() const noexcept
    {
        return id_;
    }

    const std::string&
    Telescope::getName() const noexcept
    {
        return name_;
    }

    double Telescope::getApertureMm() const noexcept
    {
        return apertureMm_;
    }

    double Telescope::getFocalLengthMm() const noexcept
    {
        return focalLengthMm_;
    }

    // ====================================
    // 4. 광학적 특성 계산
    // ====================================

    double Telescope::getFocalRatio() const noexcept
    {
        return focalLengthMm_ / apertureMm_;
    }

    double Telescope::getCollectingAreaMm2() const noexcept
    {
        const double radiusMm = apertureMm_ / 2.0;

        return std::numbers::pi_v<double> *
               radiusMm *
               radiusMm;
    }

    // ====================================
    // 5. 관측 시야 관리
    // ====================================

    const FieldOfView&
    Telescope::getFieldOfView() const noexcept
    {
        return fieldOfView_;
    }

    void Telescope::setFieldOfView(
        const FieldOfView& fieldOfView
    )
    {
        fieldOfView_ = fieldOfView;
    }
}