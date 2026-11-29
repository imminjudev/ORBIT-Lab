#include "astronomy/SatellitePhotometricProperties.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    // 1. NORAD ID 검증
    void SatellitePhotometricProperties::validateNoradId(
        int noradId
    )
    {
        if (noradId <= 0)
        {
            throw std::invalid_argument(
                "NORAD ID must be positive."
            );
        }
    }

    // 2. 투영 면적 검증
    void SatellitePhotometricProperties::validateProjectedArea(
        double areaM2
    )
    {
        if (!std::isfinite(areaM2) || areaM2 <= 0.0)
        {
            throw std::invalid_argument(
                "Projected area must be finite and positive."
            );
        }
    }

    // 3. 확산 반사율 검증
    void SatellitePhotometricProperties::validateReflectance(
        double reflectance
    )
    {
        if (
            !std::isfinite(reflectance) ||
            reflectance < 0.0 ||
            reflectance > 1.0
        )
        {
            throw std::invalid_argument(
                "Diffuse reflectance must be between 0 and 1."
            );
        }
    }

    // 4. 데이터 출처 검증
    void SatellitePhotometricProperties::validateSource(
        PhotometricPropertySource source
    )
    {
        switch (source)
        {
        case PhotometricPropertySource::Assumed:
        case PhotometricPropertySource::Estimated:
        case PhotometricPropertySource::Measured:
            return;

        default:
            throw std::invalid_argument(
                "Invalid photometric property source."
            );
        }
    }

    // 5. 생성자
    SatellitePhotometricProperties::
        SatellitePhotometricProperties(
            int noradId,
            double projectedAreaM2,
            double diffuseReflectance,
            PhotometricPropertySource source
        )
        : noradId_(noradId),
          projectedAreaM2_(projectedAreaM2),
          diffuseReflectance_(diffuseReflectance),
          source_(source)
    {
        validateNoradId(noradId_);
        validateProjectedArea(projectedAreaM2_);
        validateReflectance(diffuseReflectance_);
        validateSource(source_);
    }

    // 6. 기본 Getter
    int SatellitePhotometricProperties::
        getNoradId() const noexcept
    {
        return noradId_;
    }

    double SatellitePhotometricProperties::
        getProjectedAreaM2() const noexcept
    {
        return projectedAreaM2_;
    }

    double SatellitePhotometricProperties::
        getDiffuseReflectance() const noexcept
    {
        return diffuseReflectance_;
    }

    PhotometricPropertySource
    SatellitePhotometricProperties::
        getSource() const noexcept
    {
        return source_;
    }

    // 7. 기하학적 반사율
    //
    // Lambertian Sphere:
    // p = (2 / 3) * rho
    //
    // p   : Geometric Albedo
    // rho : Diffuse Reflectance
    double SatellitePhotometricProperties::
        getGeometricAlbedo() const noexcept
    {
        return (2.0 / 3.0) * diffuseReflectance_;
    }

    // 8. 등가 구 반지름
    //
    // A = pi * r^2
    // r = sqrt(A / pi)
    double SatellitePhotometricProperties::
        getEquivalentRadiusM() const noexcept
    {
        // 매우 작은 면적에서 나눗셈 언더플로를
        // 줄이기 위해 제곱근을 각각 계산한다.
        return
            std::sqrt(projectedAreaM2_) /
            std::sqrt(std::numbers::pi_v<double>);
    }

    double SatellitePhotometricProperties::
        getEquivalentDiameterM() const noexcept
    {
        return 2.0 * getEquivalentRadiusM();
    }

    // 9. 데이터 출처 확인
    bool SatellitePhotometricProperties::
        isAssumed() const noexcept
    {
        return source_ ==
            PhotometricPropertySource::Assumed;
    }

    bool SatellitePhotometricProperties::
        isEstimated() const noexcept
    {
        return source_ ==
            PhotometricPropertySource::Estimated;
    }

    bool SatellitePhotometricProperties::
        isMeasured() const noexcept
    {
        return source_ ==
            PhotometricPropertySource::Measured;
    }

    // 10. 반사 가능 여부
    bool SatellitePhotometricProperties::
        isReflective() const noexcept
    {
        return diffuseReflectance_ > 0.0;
    }
}