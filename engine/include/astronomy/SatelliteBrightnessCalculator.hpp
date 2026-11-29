#pragma once

#include "astronomy/SatelliteBrightnessConfig.hpp"
#include "astronomy/SatelliteBrightnessResult.hpp"
#include "astronomy/SatellitePhotometricProperties.hpp"
#include "satellite/SatelliteState.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"

namespace orbit
{
    // 위성의 반사광 및 겉보기 등급 계산
    class SatelliteBrightnessCalculator
    {
    private:
        SatelliteBrightnessConfig config_;

        static void validateDistance(double distanceKm);

        static void validateFraction(double fraction);

        static double fluxFromLog10(double logFlux);

        static SatelliteBrightnessStatus classify(
            const SatelliteBrightnessResult& result
        ) noexcept;

    public:
        explicit SatelliteBrightnessCalculator(
            const SatelliteBrightnessConfig& config = {}
        );

        const SatelliteBrightnessConfig&
        getConfig() const noexcept;

        // 물리적 반사 모델 기반 상대 광속 계산
        // 기준 광속: 1 AU에서 관측한 태양
        static double calculateRelativeFlux(
            const SatellitePhotometricProperties& properties,
            double observerDistanceKm,
            double sunDistanceKm,
            double phaseFunction,
            double illuminationFraction
        );

        // 상대 광속을 겉보기 등급으로 변환
        static double fluxToMagnitude(
            double relativeFlux,
            double solarMagnitude = -26.74
        );

        // 겉보기 등급을 상대 광속으로 변환
        static double magnitudeToFlux(
            double apparentMagnitude,
            double solarMagnitude = -26.74
        );

        // 위성의 상태 벡터 기반 밝기 계산
        SatelliteBrightnessResult calculate(
            const SatelliteState& satellite,
            const Observer& observer,
            const SatellitePhotometricProperties& properties
        ) const;

        // SGP4 궤도 전파 기반 밝기 계산
        SatelliteBrightnessResult calculate(
            const SGP4Propagator& propagator,
            const Observer& observer,
            const SatellitePhotometricProperties& properties,
            const TimeUtils::TimePoint& time
        ) const;
    };
}