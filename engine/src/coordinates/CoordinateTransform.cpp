
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <numbers>

namespace orbit
{
    namespace
    {
        constexpr double PI =
            std::numbers::pi_v<double>;

        constexpr double TWO_PI = 2.0 * PI;

        // 지구 평균 자전 각속도 (rad/s)
        constexpr double EARTH_ROTATION_RATE =
            7.29211514670698e-5;
    }

    double CoordinateTransform::calculateGMST(
        const TimeUtils::TimePoint& time
    )
    {
        // UTC를 UT1로 근사
        const double jd =
            TimeUtils::toJulianDate(time);

        // J2000 이후 율리우스 세기
        const double t =
            (jd - 2451545.0) / 36525.0;

        // GMST (초 단위)
        const double gmstSeconds =
            67310.54841
            + (876600.0 * 3600.0
            + 8640184.812866) * t
            + 0.093104 * t * t
            - 6.2e-6 * t * t * t;

        // 라디안으로 변환
        double gmst = std::fmod(
            gmstSeconds * TWO_PI / 86400.0,
            TWO_PI
        );

        // 0 ~ 2PI 범위로 정규화
        if (gmst < 0.0)
        {
            gmst += TWO_PI;
        }

        return gmst;
    }

    Vector3 CoordinateTransform::rotateZ(
        const Vector3& vector,
        double angle
    )
    {
        const double c = std::cos(angle);
        const double s = std::sin(angle);

        return Vector3(
            c * vector.getX()
                + s * vector.getY(),

            -s * vector.getX()
                + c * vector.getY(),

            vector.getZ()
        );
    }

    EarthFixedState
    CoordinateTransform::temeToECEF(
        const SatelliteState& state
    )
    {
        const double gmst =
            calculateGMST(state.timestamp);

        // 위치 벡터 회전
        const Vector3 position =
            rotateZ(state.position, gmst);

        // 속도 벡터 회전
        const Vector3 rotatedVelocity =
            rotateZ(state.velocity, gmst);

        // 지구 자전 각속도 벡터
        const Vector3 omega(
            0.0,
            0.0,
            EARTH_ROTATION_RATE
        );

        // 회전 좌표계의 상대 속도
        const Vector3 velocity =
            rotatedVelocity
            - omega.cross(position);

        EarthFixedState result;

        result.noradId = state.noradId;
        result.position = position;
        result.velocity = velocity;
        result.timestamp = state.timestamp;

        return result;
    }
}
