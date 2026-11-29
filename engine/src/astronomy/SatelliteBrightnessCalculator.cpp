#include "astronomy/SatelliteBrightnessCalculator.hpp"
#include "astronomy/SatelliteDirectionCalculator.hpp"
#include "astronomy/SolarPositionCalculator.hpp"
#include "astronomy/SolarPhaseCalculator.hpp"
#include "astronomy/EclipseCalculator.hpp"
#include "astronomy/AtmosphericExtinctionCalculator.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace orbit
{
    namespace
    {
        // Lambertian Sphere 상대 광속의 상용로그
        //
        // F = p * (A / pi) / d^2
        //     * Phi(alpha) * I * (AU / r)^2
        //
        // p   : 기하학적 반사율
        // A   : 투영 면적 (m^2)
        // d   : 관측자 거리 (m)
        // r   : 태양과 위성 사이의 거리 (km)
        // Phi : 위상 함수
        // I   : 태양 조명 비율
        double calculateLogFlux(
            const SatellitePhotometricProperties& properties,
            double observerDistanceKm,
            double sunDistanceKm,
            double phaseFunction,
            double illuminationFraction
        )
        {
            if (
                !properties.isReflective() ||
                phaseFunction == 0.0 ||
                illuminationFraction == 0.0
            )
            {
                return -std::numeric_limits<double>::infinity();
            }

            // 로그 공간에서 계산하여 곱셈 과정의
            // 오버플로 및 언더플로를 줄인다.
            const double logAlbedo =
                std::log10(2.0 / 3.0) +
                std::log10(properties.getDiffuseReflectance());

            const double logArea =
                std::log10(properties.getProjectedAreaM2());

            // km -> m 변환을 로그 공간에서 수행
            const double logObserverDistance =
                std::log10(observerDistanceKm) + 3.0;

            const double logSolarDistanceCorrection =
                2.0 *
                (
                    std::log10(SatelliteBrightnessConfig::AU_KM) -
                    std::log10(sunDistanceKm)
                );

            return
                logAlbedo +
                logArea -
                std::log10(std::numbers::pi_v<double>) -
                2.0 * logObserverDistance +
                std::log10(phaseFunction) +
                std::log10(illuminationFraction) +
                logSolarDistanceCorrection;
        }

        // 로그 광속을 직접 등급으로 변환
        double magnitudeFromLogFlux(
            double logFlux,
            double solarMagnitude
        )
        {
            if (
                logFlux ==
                -std::numeric_limits<double>::infinity()
            )
            {
                return std::numeric_limits<double>::infinity();
            }

            const double magnitude =
                solarMagnitude - 2.5 * logFlux;

            if (!std::isfinite(magnitude))
            {
                throw std::overflow_error(
                    "Apparent magnitude overflow."
                );
            }

            return magnitude;
        }
    }

    // 1. 생성자
    SatelliteBrightnessCalculator::SatelliteBrightnessCalculator(
        const SatelliteBrightnessConfig& config
    )
        : config_(config)
    {
        config_.validate();
    }

    const SatelliteBrightnessConfig&
    SatelliteBrightnessCalculator::getConfig() const noexcept
    {
        return config_;
    }

    // 2. 거리 유효성 검사
    void SatelliteBrightnessCalculator::validateDistance(
        double distanceKm
    )
    {
        if (!std::isfinite(distanceKm) || distanceKm <= 0.0)
        {
            throw std::invalid_argument(
                "Distance must be finite and positive."
            );
        }
    }

    // 3. 비율 유효성 검사
    void SatelliteBrightnessCalculator::validateFraction(
        double fraction
    )
    {
        if (
            !std::isfinite(fraction) ||
            fraction < 0.0 ||
            fraction > 1.0
        )
        {
            throw std::invalid_argument(
                "Fraction must be between 0 and 1."
            );
        }
    }

    // 4. 로그 광속을 일반 광속으로 변환
    double SatelliteBrightnessCalculator::fluxFromLog10(
        double logFlux
    )
    {
        if (
            logFlux ==
            -std::numeric_limits<double>::infinity()
        )
        {
            return 0.0;
        }

        const double flux = std::pow(10.0, logFlux);

        if (!std::isfinite(flux))
        {
            throw std::overflow_error(
                "Relative flux overflow."
            );
        }

        return flux;
    }

    // 5. 상대 광속 계산
    double SatelliteBrightnessCalculator::calculateRelativeFlux(
        const SatellitePhotometricProperties& properties,
        double observerDistanceKm,
        double sunDistanceKm,
        double phaseFunction,
        double illuminationFraction
    )
    {
        validateDistance(observerDistanceKm);
        validateDistance(sunDistanceKm);
        validateFraction(phaseFunction);
        validateFraction(illuminationFraction);

        const double logFlux = calculateLogFlux(
            properties,
            observerDistanceKm,
            sunDistanceKm,
            phaseFunction,
            illuminationFraction
        );

        return fluxFromLog10(logFlux);
    }

    // 6. 상대 광속 -> 겉보기 등급
    //
    // m = m_sun - 2.5 * log10(F)
    double SatelliteBrightnessCalculator::fluxToMagnitude(
        double relativeFlux,
        double solarMagnitude
    )
    {
        if (
            !std::isfinite(relativeFlux) ||
            relativeFlux < 0.0 ||
            !std::isfinite(solarMagnitude)
        )
        {
            throw std::invalid_argument(
                "Invalid flux or solar magnitude."
            );
        }

        if (relativeFlux == 0.0)
        {
            return std::numeric_limits<double>::infinity();
        }

        return magnitudeFromLogFlux(
            std::log10(relativeFlux),
            solarMagnitude
        );
    }

    // 7. 겉보기 등급 -> 상대 광속
    //
    // F = 10^[-0.4 * (m - m_sun)]
    double SatelliteBrightnessCalculator::magnitudeToFlux(
        double apparentMagnitude,
        double solarMagnitude
    )
    {
        if (
            !std::isfinite(solarMagnitude) ||
            std::isnan(apparentMagnitude) ||
            apparentMagnitude ==
                -std::numeric_limits<double>::infinity()
        )
        {
            throw std::invalid_argument(
                "Invalid apparent or solar magnitude."
            );
        }

        if (
            apparentMagnitude ==
            std::numeric_limits<double>::infinity()
        )
        {
            return 0.0;
        }

        // 먼저 0.4를 곱하여 큰 값의 뺄셈
        // 과정에서 발생할 수 있는 오버플로 방지
        const double logFlux =
            0.4 * solarMagnitude -
            0.4 * apparentMagnitude;

        return fluxFromLog10(logFlux);
    }

    // 8. 밝기 기반 관측 후보 상태 판정
    SatelliteBrightnessStatus
    SatelliteBrightnessCalculator::classify(
        const SatelliteBrightnessResult& result
    ) noexcept
    {
        if (!result.aboveHorizon)
        {
            return SatelliteBrightnessStatus::BelowHorizon;
        }

        if (!result.meetsMinimumAltitude)
        {
            return SatelliteBrightnessStatus::BelowMinimumAltitude;
        }

        if (!result.hasReflectedSunlight())
        {
            return SatelliteBrightnessStatus::NoReflectedSunlight;
        }

        if (result.config.requireDarkSky && !result.darkEnough)
        {
            return SatelliteBrightnessStatus::SkyTooBright;
        }

        if (!result.meetsMagnitudeThreshold)
        {
            return SatelliteBrightnessStatus::FainterThanThreshold;
        }

        return SatelliteBrightnessStatus::BrightEnough;
    }

    // 9. 위성 상태 기반 밝기 계산
    SatelliteBrightnessResult
    SatelliteBrightnessCalculator::calculate(
        const SatelliteState& satellite,
        const Observer& observer,
        const SatellitePhotometricProperties& properties
    ) const
    {
        // 위성 식별번호 일치 여부 확인
        if (satellite.noradId != properties.getNoradId())
        {
            throw std::invalid_argument(
                "Satellite and photometric NORAD IDs differ."
            );
        }

        SatelliteBrightnessResult result;

        result.noradId = satellite.noradId;
        result.timestamp = satellite.timestamp;
        result.config = config_;

        // 9-1. 광학 특성 저장
        result.propertySource = properties.getSource();
        result.projectedAreaM2 = properties.getProjectedAreaM2();
        result.diffuseReflectance = properties.getDiffuseReflectance();
        result.geometricAlbedo = properties.getGeometricAlbedo();

        // 9-2. 관측자 기준 위성 방향 계산
        result.satelliteDirection =
            SatelliteDirectionCalculator::calculate(
                satellite,
                observer
            );

        result.observerDistanceKm =
            result.satelliteDirection.rangeKm;

        // 9-3. 태양 위치 계산
        result.solarPosition =
            SolarPositionCalculator::calculate(
                satellite.timestamp
            );

        result.solarObservation =
            SolarPositionCalculator::observe(
                result.solarPosition,
                observer.getLocation()
            );

        // 9-4. 공통 근사 ECEF 좌표계 사용
        const auto earthFixedState =
            CoordinateTransform::temeToECEF(satellite);

        const Vector3 sunPosition =
            SolarPositionCalculator::toECEF(
                result.solarPosition
            );

        const Vector3 observerPosition =
            observer.getECEFPosition();

        // 9-5. 태양과 위성 사이의 거리 계산
        const Vector3 satelliteToSun =
            sunPosition - earthFixedState.position;

        result.sunDistanceKm = std::hypot(
            satelliteToSun.getX(),
            satelliteToSun.getY(),
            satelliteToSun.getZ()
        );

        validateDistance(result.sunDistanceKm);
        validateDistance(result.observerDistanceKm);

        result.sunDistanceAU =
            result.sunDistanceKm /
            SatelliteBrightnessConfig::AU_KM;

        // 9-6. 지구 그림자 및 일조 상태 계산
        result.eclipse = EclipseCalculator::calculate(
            earthFixedState.position,
            sunPosition,
            satellite.timestamp
        );

        validateFraction(
            result.eclipse.illuminationFraction
        );

        // 9-7. 태양 위상각 계산
        result.phaseAngleDeg =
            SolarPhaseCalculator::calculatePhaseAngleDeg(
                earthFixedState.position,
                sunPosition,
                observerPosition
            );

        result.phaseFunction =
            SolarPhaseCalculator::lambertianPhaseFunction(
                result.phaseAngleDeg
            );

        result.phaseMagnitudeLoss =
            SolarPhaseCalculator::calculatePhaseMagnitudeLoss(
                result.phaseAngleDeg
            );

        // 9-8. 일조 감소에 따른 등급 변화
        const double illumination =
            result.eclipse.illuminationFraction;

        if (illumination > 0.0)
        {
            result.illuminationMagnitudeLoss =
                -2.5 * std::log10(illumination);
        }

        // 9-9. 대기권 외부 반사광 계산
        const double intrinsicLogFlux = calculateLogFlux(
            properties,
            result.observerDistanceKm,
            result.sunDistanceKm,
            result.phaseFunction,
            illumination
        );

        result.intrinsicRelativeFlux =
            fluxFromLog10(intrinsicLogFlux);

        // 광속 표현 범위보다 작은 값도
        // 로그 공간에서는 등급 계산이 가능하다.
        result.intrinsicApparentMagnitude =
            magnitudeFromLogFlux(
                intrinsicLogFlux,
                config_.solarApparentMagnitude
            );

        // 9-10. 관측 조건 검사
        result.aboveHorizon =
            result.satelliteDirection.isAboveHorizon();

        result.meetsMinimumAltitude =
            result.aboveHorizon &&
            result.getSatelliteAltitudeDeg() >=
                config_.minimumSatelliteAltitudeDeg;

        result.darkEnough =
            result.getSolarAltitudeDeg() <=
            config_.maximumSolarAltitudeDeg;

        // 9-11. 지평선 위에서만 관측 밝기 계산
        if (result.aboveHorizon)
        {
            result.airMass =
                AtmosphericExtinctionCalculator::calculateAirMass(
                    result.getSatelliteAltitudeDeg()
                );

            if (config_.applyAtmosphericExtinction)
            {
                result.atmosphericExtinctionMagnitude =
                    AtmosphericExtinctionCalculator::
                        calculateExtinctionMagnitude(
                            result.airMass.value(),
                            config_.extinctionCoefficient
                        );

                result.atmosphericExtinctionApplied = true;
            }

            const double observedLogFlux =
                intrinsicLogFlux -
                0.4 * result.atmosphericExtinctionMagnitude;

            result.relativeFlux =
                fluxFromLog10(observedLogFlux);

            result.apparentMagnitude =
                magnitudeFromLogFlux(
                    observedLogFlux,
                    config_.solarApparentMagnitude
                );

            result.meetsMagnitudeThreshold =
                result.hasFiniteApparentMagnitude() &&
                result.apparentMagnitude.value() <=
                    config_.limitingMagnitude;
        }

        // 9-12. 물리 모델 및 좌표계 근사 경고
        result.usedApproximateFrameTransform = true;
        result.usedLambertianApproximation = true;

        // 9-13. 최종 밝기 상태 분류
        result.status = classify(result);

        return result;
    }

    // 10. SGP4 기반 밝기 계산
    SatelliteBrightnessResult
    SatelliteBrightnessCalculator::calculate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const SatellitePhotometricProperties& properties,
        const TimeUtils::TimePoint& time
    ) const
    {
        if (!propagator.isInitialized())
        {
            throw std::invalid_argument(
                "SGP4 propagator is not initialized."
            );
        }

        const SatelliteState satellite =
            propagator.propagate(time);

        return calculate(
            satellite,
            observer,
            properties
        );
    }
}