#pragma once

namespace orbit
{
    // 대기 소광 및 대기질량 계산
    //
    // Kasten-Young (1989) Air Mass Model 사용
    class AtmosphericExtinctionCalculator
    {
    private:
        static void validateAltitude(double altitudeDeg);

        static void validateCoefficient(double coefficient);

        static void validateAirMass(double airMass);

    public:
        AtmosphericExtinctionCalculator() = delete;

        // 1. 대기질량 계산
        //
        // 입력: 위성 고도각 (0~90 degrees)
        // 지평선 아래의 고도각은 허용하지 않는다.
        static double calculateAirMass(
            double altitudeDeg
        );

        // 2. 대기질량 기반 소광 등급 계산
        //
        // coefficient: mag / airmass
        static double calculateExtinctionMagnitude(
            double airMass,
            double coefficient
        );

        // 3. 고도각 기반 소광 등급 계산
        static double calculateExtinctionAtAltitude(
            double altitudeDeg,
            double coefficient
        );

        // 4. 대기 투과율 계산
        //
        // 반환 범위: 0.0 ~ 1.0
        static double calculateTransmission(
            double extinctionMagnitude
        );

        // 5. 대기 소광이 적용된 겉보기 등급
        static double applyExtinction(
            double apparentMagnitude,
            double altitudeDeg,
            double coefficient
        );

        // 6. 대기 소광이 적용된 상대 광속
        static double applyExtinctionToFlux(
            double relativeFlux,
            double altitudeDeg,
            double coefficient
        );
    };
}