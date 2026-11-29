#pragma once

#include <cmath>
#include <limits>
#include <optional>

#include "core/TimeUtils.hpp"
#include "astronomy/SatellitePhotometricProperties.hpp"
#include "astronomy/SatelliteDirection.hpp"
#include "astronomy/SatelliteBrightnessConfig.hpp"
#include "astronomy/SolarPosition.hpp"
#include "astronomy/EclipseState.hpp"

namespace orbit
{
    // 위성의 광학적 방해 후보 상태
    enum class SatelliteBrightnessStatus
    {
        BelowHorizon,
        BelowMinimumAltitude,
        NoReflectedSunlight,
        SkyTooBright,
        FainterThanThreshold,
        BrightEnough
    };

    struct SatelliteBrightnessResult
    {
        // 1. 위성 식별 및 계산 시각
        int noradId{0};

        TimeUtils::TimePoint timestamp{};

        // 2. 사용된 설정 및 광학 특성
        SatelliteBrightnessConfig config;

        PhotometricPropertySource propertySource{
            PhotometricPropertySource::Assumed
        };

        double projectedAreaM2{0.0};
        double diffuseReflectance{0.0};
        double geometricAlbedo{0.0};

        // 3. 위성 방향 및 태양 위치
        SatelliteDirection satelliteDirection;

        SolarPosition solarPosition;
        SolarObservation solarObservation;

        // 4. 지구 그림자 및 조명 상태
        EclipseState eclipse;

        // 5. 거리 정보
        double observerDistanceKm{0.0};
        double sunDistanceKm{0.0};
        double sunDistanceAU{0.0};

        // 6. 태양 위상각 및 위상 함수
        double phaseAngleDeg{0.0};
        double phaseFunction{0.0};

        double phaseMagnitudeLoss{
            std::numeric_limits<double>::infinity()
        };

        // 7. 조명 감소 효과
        double illuminationMagnitudeLoss{
            std::numeric_limits<double>::infinity()
        };

        // 8. 대기 소광
        //
        // 지평선 아래에서는 계산하지 않는다.
        std::optional<double> airMass;

        double atmosphericExtinctionMagnitude{0.0};

        bool atmosphericExtinctionApplied{false};

        // 9. 대기권 외부 반사광 밝기
        //
        // 반사광이 없는 경우 양의 무한대
        double intrinsicApparentMagnitude{
            std::numeric_limits<double>::infinity()
        };

        // 태양광 대비 대기권 외부 반사광 비율
        double intrinsicRelativeFlux{0.0};

        // 10. 최종 겉보기 등급
        //
        // 대기 소광을 포함한 모델 추정값
        std::optional<double> apparentMagnitude;

        // 태양광 대비 최종 반사광 비율
        std::optional<double> relativeFlux;

        // 11. 관측 및 품질 상태
        bool aboveHorizon{false};
        bool meetsMinimumAltitude{false};
        bool darkEnough{false};
        bool meetsMagnitudeThreshold{false};

        bool usedApproximateFrameTransform{true};

        bool usedLambertianApproximation{true};

        SatelliteBrightnessStatus status{
            SatelliteBrightnessStatus::BelowHorizon
        };

        // 12. 기본 Getter
        double getSatelliteAltitudeDeg() const noexcept
        {
            return satelliteDirection.horizontal.altitudeDeg;
        }

        double getSolarAltitudeDeg() const noexcept
        {
            return solarObservation.elevation;
        }

        double getIlluminationFraction() const noexcept
        {
            return eclipse.illuminationFraction;
        }

        double getLimitingMagnitude() const noexcept
        {
            return config.limitingMagnitude;
        }

        // 13. 조명 상태 확인
        bool isFullySunlit() const noexcept
        {
            return eclipse.isFullySunlit();
        }

        bool isIlluminated() const noexcept
        {
            return eclipse.isIlluminated();
        }

        bool isInUmbra() const noexcept
        {
            return eclipse.isInUmbra();
        }

        // 14. 반사광 존재 여부
        bool hasReflectedSunlight() const noexcept
        {
            return
                projectedAreaM2 > 0.0 &&
                diffuseReflectance > 0.0 &&
                phaseFunction > 0.0 &&
                eclipse.illuminationFraction > 0.0;
        }

        // 15. 유한한 겉보기 등급 존재 여부
        bool hasFiniteApparentMagnitude() const noexcept
        {
            return
                apparentMagnitude.has_value() &&
                std::isfinite(apparentMagnitude.value());
        }

        // 16. 관측 조건 충족 여부
        bool meetsObservationConditions() const noexcept
        {
            return
                aboveHorizon &&
                meetsMinimumAltitude &&
                (!config.requireDarkSky || darkEnough);
        }

        // 17. 밝기 기반 방해 후보 판정
        //
        // 실제 영상 손상 여부는 의미하지 않는다.
        // FOV 및 노출 구간 검사와 함께 사용해야 한다.
        bool isBrightnessCandidate() const noexcept
        {
            return
                status ==
                    SatelliteBrightnessStatus::BrightEnough &&
                meetsObservationConditions() &&
                hasReflectedSunlight() &&
                hasFiniteApparentMagnitude() &&
                meetsMagnitudeThreshold;
        }

        // 18. 광학 특성 데이터 출처 확인
        bool usesAssumedProperties() const noexcept
        {
            return propertySource ==
                PhotometricPropertySource::Assumed;
        }

        bool usesMeasuredProperties() const noexcept
        {
            return propertySource ==
                PhotometricPropertySource::Measured;
        }

        // 19. 모델 근사 경고
        bool hasQualityWarnings() const noexcept
        {
            return
                usedApproximateFrameTransform ||
                usedLambertianApproximation ||
                !usesMeasuredProperties();
        }
    };
}