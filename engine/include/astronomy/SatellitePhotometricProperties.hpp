#pragma once

namespace orbit
{
    // 위성 광학 특성 데이터의 출처
    enum class PhotometricPropertySource
    {
        Assumed,
        Estimated,
        Measured
    };

    // 위성의 광학적 반사 특성
    //
    // Lambertian Sphere 근사 모델을 사용한다.
    class SatellitePhotometricProperties
    {
    private:
        int noradId_;

        // 유효 투영 면적 (m^2)
        double projectedAreaM2_;

        // 확산 반사율 (0.0 ~ 1.0)
        double diffuseReflectance_;

        PhotometricPropertySource source_;

        static void validateNoradId(int noradId);

        static void validateProjectedArea(double areaM2);

        static void validateReflectance(double reflectance);

        static void validateSource(
            PhotometricPropertySource source
        );

    public:
        SatellitePhotometricProperties(
            int noradId,
            double projectedAreaM2,
            double diffuseReflectance,
            PhotometricPropertySource source =
                PhotometricPropertySource::Assumed
        );

        // 기본 Getter
        int getNoradId() const noexcept;

        double getProjectedAreaM2() const noexcept;

        double getDiffuseReflectance() const noexcept;

        PhotometricPropertySource getSource() const noexcept;

        // Lambertian Sphere의 기하학적 반사율
        double getGeometricAlbedo() const noexcept;

        // 동일 투영 면적을 갖는 구의 반지름 (m)
        double getEquivalentRadiusM() const noexcept;

        double getEquivalentDiameterM() const noexcept;

        // 데이터 출처 확인
        bool isAssumed() const noexcept;

        bool isEstimated() const noexcept;

        bool isMeasured() const noexcept;

        // 반사광 발생 가능 여부
        bool isReflective() const noexcept;
    };
}