#pragma once

#include <cmath>
#include <cstddef>
#include <stdexcept>

#include "astronomy/SatelliteBrightnessConfig.hpp"

namespace orbit
{
    // 밝기 기반 노출 방해 분석 설정
    struct BrightnessInterferenceConfig
    {
        // 위성 밝기 계산 설정
        SatelliteBrightnessConfig brightnessConfig;

        // 밝기 분석 최대 샘플링 간격 (seconds)
        double samplingStepSeconds{1.0};

        // 단일 노출당 최대 밝기 평가 횟수
        std::size_t maxEvaluations{2000000};

        // 광학 특성 데이터가 누락되었을 때
        // 예외를 발생시킬 것인지 결정한다.
        //
        // false: 해당 구간을 미확인 상태로 처리
        // true : 예외 발생
        bool requirePhotometricProperties{false};

        void validate() const
        {
            brightnessConfig.validate();

            if (
                !std::isfinite(samplingStepSeconds) ||
                samplingStepSeconds <= 0.0
            )
            {
                throw std::invalid_argument(
                    "Brightness sampling step must be "
                    "finite and positive."
                );
            }

            if (maxEvaluations == 0)
            {
                throw std::invalid_argument(
                    "Brightness evaluation budget "
                    "must be positive."
                );
            }
        }
    };
}