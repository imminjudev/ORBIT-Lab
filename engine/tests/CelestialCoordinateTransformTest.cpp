#include "astronomy/CelestialCoordinateTransform.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

using namespace orbit;

namespace
{
    using Transform =
        CelestialCoordinateTransform;

    constexpr double TOLERANCE =
        1.0e-9;

    bool near(
        double actual,
        double expected,
        double tolerance = TOLERANCE
    )
    {
        return std::isfinite(actual) &&
            std::abs(actual - expected) <= tolerance;
    }

    bool nearAngle(
        double actual,
        double expected,
        double tolerance = TOLERANCE
    )
    {
        return near(
            Transform::normalizeSignedDegrees(
                actual - expected
            ),
            0.0,
            tolerance
        );
    }

    bool nearVector(
        const Vector3& a,
        const Vector3& b
    )
    {
        return
            near(a.getX(), b.getX()) &&
            near(a.getY(), b.getY()) &&
            near(a.getZ(), b.getZ());
    }

    template<class E, class F>
    bool rejects(F&& function)
    {
        try
        {
            function();
        }
        catch (const E&)
        {
            return true;
        }

        return false;
    }
}

int main()
{
    std::size_t passed = 0;
    std::size_t total = 0;

    const auto check =
        [&](const char* name, bool ok)
    {
        ++total;

        if (ok)
        {
            ++passed;
        }

        std::cout
            << "[" << name << "] "
            << (ok ? "PASS" : "FAIL")
            << "\n";
    };

    try
    {
        // ====================================
        // 1. 각도 정규화
        // ====================================

        check(
            "ANGLE NORMALIZATION",

            near(
                Transform::normalizeDegrees(-10.0),
                350.0
            ) &&

            near(
                Transform::normalizeDegrees(720.0),
                0.0
            ) &&

            near(
                Transform::normalizeDegrees(370.0),
                10.0
            )
        );

        // ====================================
        // 2. 부호 있는 각도 정규화
        // ====================================

        check(
            "SIGNED NORMALIZATION",

            near(
                Transform::normalizeSignedDegrees(190.0),
                -170.0
            ) &&

            near(
                Transform::normalizeSignedDegrees(-190.0),
                170.0
            ) &&

            near(
                Transform::normalizeSignedDegrees(180.0),
                -180.0
            )
        );

        // ====================================
        // 3. 적경 단위 변환
        // ====================================

        check(
            "RA HOURS CONVERSION",

            near(
                Transform::hoursToDegrees(6.0),
                90.0
            ) &&

            near(
                Transform::hoursToDegrees(24.0),
                0.0
            ) &&

            near(
                Transform::degreesToHours(270.0),
                18.0
            )
        );

        // ====================================
        // 4. J2000 항성시 기준
        // ====================================

        const auto j2000 =
            TimeUtils::parseISO8601(
                "2000-01-01T12:00:00Z"
            );

        const double gmst =
            Transform::greenwichMeanSiderealTime(
                j2000
            );

        check(
            "J2000 GMST",

            near(
                TimeUtils::toJulianDate(j2000),
                2451545.0,
                1.0e-8
            ) &&

            nearAngle(
                gmst,
                280.46061837,
                1.0e-7
            )
        );

        // ====================================
        // 5. 하루 뒤 항성시 증가량
        // ====================================

        const auto nextDay =
            j2000 + std::chrono::hours(24);

        const double nextGMST =
            Transform::greenwichMeanSiderealTime(
                nextDay
            );

        check(
            "SIDEREAL DAY ADVANCE",

            nearAngle(
                nextGMST - gmst,
                0.98564736629,
                1.0e-7
            )
        );

        // ====================================
        // 6. 관측자 경도 반영
        // ====================================

        const auto eastSidereal =
            Transform::calculateSiderealTime(
                j2000,
                90.0
            );

        const auto westSidereal =
            Transform::calculateSiderealTime(
                j2000,
                -90.0
            );

        check(
            "LOCAL SIDEREAL TIME",

            nearAngle(
                eastSidereal.localMeanDeg,
                gmst + 90.0
            ) &&

            nearAngle(
                westSidereal.localMeanDeg,
                gmst - 90.0
            )
        );

        // ====================================
        // 7. 시간각
        // ====================================

        check(
            "HOUR ANGLE",

            near(
                Transform::hourAngle(90.0, 60.0),
                30.0
            ) &&

            near(
                Transform::hourAngle(10.0, 350.0),
                20.0
            ) &&

            near(
                Transform::hourAngle(350.0, 10.0),
                -20.0
            )
        );

        // ====================================
        // 8. 적도 방향 벡터
        // ====================================

        check(
            "EQUATORIAL BASIS VECTORS",

            nearVector(
                Transform::equatorialToUnitVector(
                    {0.0, 0.0}
                ),
                Vector3(1, 0, 0)
            ) &&

            nearVector(
                Transform::equatorialToUnitVector(
                    {90.0, 0.0}
                ),
                Vector3(0, 1, 0)
            ) &&

            nearVector(
                Transform::equatorialToUnitVector(
                    {0.0, 90.0}
                ),
                Vector3(0, 0, 1)
            )
        );

        // ====================================
        // 9. ENU 기준 방향
        // ====================================

        check(
            "ENU BASIS VECTORS",

            nearVector(
                Transform::horizontalToENU(
                    {0.0, 0.0}
                ),
                Vector3(0, 1, 0)
            ) &&

            nearVector(
                Transform::horizontalToENU(
                    {90.0, 0.0}
                ),
                Vector3(1, 0, 0)
            ) &&

            nearVector(
                Transform::horizontalToENU(
                    {180.0, 0.0}
                ),
                Vector3(0, -1, 0)
            ) &&

            nearVector(
                Transform::horizontalToENU(
                    {270.0, 0.0}
                ),
                Vector3(-1, 0, 0)
            ) &&

            nearVector(
                Transform::horizontalToENU(
                    {0.0, 90.0}
                ),
                Vector3(0, 0, 1)
            )
        );

        // ====================================
        // 10. 적경 역변환
        // ====================================

        const auto equatorial =
            Transform::unitVectorToEquatorial(
                Vector3(1, 1, 0)
            );

        check(
            "CARTESIAN TO EQUATORIAL",

            equatorial.rightAscensionDefined &&

            nearAngle(
                equatorial.rightAscensionDeg,
                45.0
            ) &&

            near(
                equatorial.declinationDeg,
                0.0
            )
        );

        // ====================================
        // 11. 천구 극점
        // ====================================

        const auto northPole =
            Transform::unitVectorToEquatorial(
                Vector3(0, 0, 1)
            );

        const auto southPole =
            Transform::unitVectorToEquatorial(
                Vector3(0, 0, -1)
            );

        check(
            "CELESTIAL POLE SINGULARITY",

            !northPole.rightAscensionDefined &&
            !southPole.rightAscensionDefined &&

            near(northPole.declinationDeg, 90.0) &&
            near(southPole.declinationDeg, -90.0)
        );

        // ====================================
        // 12. 천정 및 천저
        // ====================================

        const auto zenith =
            Transform::enuToHorizontal(
                Vector3(0, 0, 1)
            );

        const auto nadir =
            Transform::enuToHorizontal(
                Vector3(0, 0, -1)
            );

        check(
            "ZENITH NADIR SINGULARITY",

            !zenith.azimuthDefined &&
            !nadir.azimuthDefined &&

            near(zenith.altitudeDeg, 90.0) &&
            near(nadir.altitudeDeg, -90.0)
        );

        // ====================================
        // 13. 자오선 남쪽 통과
        // ====================================

        const auto transit =
            Transform::equatorialToHorizontalAtLST(
                {120.0, 20.0},
                37.0,
                120.0
            );

        check(
            "MERIDIAN TRANSIT",

            transit.azimuthDefined &&

            nearAngle(
                transit.azimuthDeg,
                180.0
            ) &&

            near(
                transit.altitudeDeg,
                73.0
            )
        );

        // ====================================
        // 14. 적경과 LST가 같고
        //     적위와 위도가 같으면 천정.
        // ====================================

        const auto overhead =
            Transform::equatorialToHorizontalAtLST(
                {120.0, 37.0},
                37.0,
                120.0
            );

        check(
            "OVERHEAD TARGET",

            !overhead.azimuthDefined &&

            near(
                overhead.altitudeDeg,
                90.0
            )
        );

        // ====================================
        // 15. 동쪽 및 서쪽 지평선
        // ====================================

        const auto rising =
            Transform::equatorialToHorizontalAtLST(
                {180.0, 0.0},
                37.0,
                90.0
            );

        const auto setting =
            Transform::equatorialToHorizontalAtLST(
                {0.0, 0.0},
                37.0,
                90.0
            );

        check(
            "EAST WEST HORIZON",

            nearAngle(rising.azimuthDeg, 90.0) &&

            nearAngle(setting.azimuthDeg, 270.0) &&

            near(rising.altitudeDeg, 0.0) &&

            near(setting.altitudeDeg, 0.0)
        );

        // ====================================
        // 16. 북천구 극점의 고도
        // ====================================

        const auto poleHorizontal =
            Transform::equatorialToHorizontalAtLST(
                {0.0, 90.0, false},
                37.0,
                120.0
            );

        check(
            "NORTH CELESTIAL POLE",

            nearAngle(
                poleHorizontal.azimuthDeg,
                0.0
            ) &&

            near(
                poleHorizontal.altitudeDeg,
                37.0
            )
        );

        // ====================================
        // 17. 지평선 아래 천체
        // ====================================

        const auto below =
            Transform::equatorialToHorizontalAtLST(
                {300.0, -37.0},
                37.0,
                120.0
            );

        check(
            "BELOW HORIZON",

            near(below.altitudeDeg, -90.0) &&

            !below.azimuthDefined &&

            !below.isAboveHorizon()
        );

        // ====================================
        // 18. 기준 각거리
        // ====================================

        const EquatorialCoordinates a{0.0, 0.0};
        const EquatorialCoordinates b{90.0, 0.0};
        const EquatorialCoordinates c{180.0, 0.0};

        check(
            "ANGULAR SEPARATION",

            near(
                Transform::angularSeparationDeg(a, a),
                0.0
            ) &&

            near(
                Transform::angularSeparationDeg(a, b),
                90.0
            ) &&

            near(
                Transform::angularSeparationDeg(a, c),
                180.0
            )
        );

        // ====================================
        // 19. 적경 0/360도 경계
        // ====================================

        const EquatorialCoordinates wrapA{359.9, 0.0};
        const EquatorialCoordinates wrapB{0.1, 0.0};

        check(
            "RA WRAPAROUND SEPARATION",

            near(
                Transform::angularSeparationDeg(
                    wrapA,
                    wrapB
                ),
                0.2
            )
        );

        // ====================================
        // 20. 매우 작은 각거리
        // ====================================

        const EquatorialCoordinates smallA{0.0, 0.0};
        const EquatorialCoordinates smallB{1.0e-8, 0.0};

        check(
            "SMALL ANGULAR SEPARATION",

            near(
                Transform::angularSeparationDeg(
                    smallA,
                    smallB
                ),
                1.0e-8,
                1.0e-14
            )
        );

        // ====================================
        // 21. UTC 기반 왕복 변환
        // ====================================

        const EquatorialCoordinates target{
            120.0,
            20.0
        };

        const auto horizontal =
            Transform::equatorialToHorizontal(
                target,
                37.0,
                127.0,
                j2000
            );

        const auto recovered =
            Transform::horizontalToEquatorial(
                horizontal,
                37.0,
                127.0,
                j2000
            );

        check(
            "UTC ROUND TRIP",

            Transform::angularSeparationDeg(
                target,
                recovered
            ) < 1.0e-9
        );

        // ====================================
        // 22. 무작위 왕복 변환
        // ====================================

        std::mt19937 generator(42);

        std::uniform_real_distribution<double>
            angleDistribution(0.0, 360.0);

        std::uniform_real_distribution<double>
            latitudeDistribution(-90.0, 90.0);

        double maxRoundTripError = 0.0;
        double maxSeparationError = 0.0;

        constexpr std::size_t RANDOM_CASES =
            10000;

        for (std::size_t i = 0;
             i < RANDOM_CASES;
             ++i)
        {
            const double latitude =
                latitudeDistribution(generator);

            const double lst =
                angleDistribution(generator);

            const EquatorialCoordinates first{
                angleDistribution(generator),
                latitudeDistribution(generator)
            };

            const EquatorialCoordinates second{
                angleDistribution(generator),
                latitudeDistribution(generator)
            };

            const auto h1 =
                Transform::equatorialToHorizontalAtLST(
                    first,
                    latitude,
                    lst
                );

            const auto h2 =
                Transform::equatorialToHorizontalAtLST(
                    second,
                    latitude,
                    lst
                );

            const auto restored =
                Transform::horizontalToEquatorialAtLST(
                    h1,
                    latitude,
                    lst
                );

            const double error =
                Transform::angularSeparationDeg(
                    first,
                    restored
                );

            if (error > maxRoundTripError)
            {
                maxRoundTripError = error;
            }

            const double equatorialSeparation =
                Transform::angularSeparationDeg(
                    first,
                    second
                );

            const double horizontalSeparation =
                Transform::angularSeparationDeg(
                    h1,
                    h2
                );

            const double separationError =
                std::abs(
                    equatorialSeparation -
                    horizontalSeparation
                );

            if (separationError > maxSeparationError)
            {
                maxSeparationError = separationError;
            }
        }

        check(
            "RANDOMIZED ROUND TRIP",
            maxRoundTripError < 1.0e-9
        );

        // ====================================
        // 23. 회전에 따른 각거리 보존
        // ====================================

        check(
            "ANGULAR DISTANCE INVARIANCE",
            maxSeparationError < 1.0e-9
        );

        // ====================================
        // 24. 관측자 위치 입력 오류
        // ====================================

        check(
            "INVALID OBSERVER",

            rejects<std::invalid_argument>(
                [&]
                {
                    Transform::calculateSiderealTime(
                        j2000,
                        181.0
                    );
                }
            ) &&

            rejects<std::invalid_argument>(
                []
                {
                    Transform::equatorialToHorizontalAtLST(
                        {0.0, 0.0},
                        91.0,
                        0.0
                    );
                }
            )
        );

        // ====================================
        // 25. 천체 좌표 입력 오류
        // ====================================

        check(
            "INVALID CELESTIAL COORDINATES",

            rejects<std::invalid_argument>(
                []
                {
                    Transform::equatorialToUnitVector(
                        {0.0, 91.0}
                    );
                }
            ) &&

            rejects<std::invalid_argument>(
                []
                {
                    Transform::horizontalToENU(
                        {0.0, -91.0}
                    );
                }
            ) &&

            rejects<std::invalid_argument>(
                []
                {
                    Transform::equatorialToUnitVector(
                        {0.0, 20.0, false}
                    );
                }
            )
        );

        // ====================================
        // 26. 잘못된 방향 벡터
        // ====================================

        check(
            "INVALID DIRECTION VECTOR",

            rejects<std::invalid_argument>(
                []
                {
                    Transform::unitVectorToEquatorial(
                        Vector3(0, 0, 0)
                    );
                }
            ) &&

            rejects<std::invalid_argument>(
                []
                {
                    Transform::enuToHorizontal(
                        Vector3(
                            std::numeric_limits<double>
                                ::infinity(),
                            0,
                            0
                        )
                    );
                }
            )
        );

        // ====================================
        // 27. 매우 큰 방향 벡터
        // ====================================

        check(
            "LARGE VECTOR NORMALIZATION",

            near(
                Transform::angularSeparationDeg(
                    Vector3(1.0e308, 1.0e308, 0),
                    Vector3(1, 1, 0)
                ),
                0.0
            )
        );

        // ====================================
        // 최종 결과
        // ====================================

        std::cout
            << "\n[NUMERICAL STATISTICS]\n"

            << "Random Cases: "
            << RANDOM_CASES << "\n"

            << std::scientific

            << "Max Round Trip Error: "
            << maxRoundTripError << " deg\n"

            << "Max Separation Error: "
            << maxSeparationError << " deg\n"

            << "\n====================================\n"
            << "     CELESTIAL COORDINATE TEST\n"
            << "====================================\n"

            << "Passed: "
            << passed << " / "
            << total << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what()
            << "\n";

        return 1;
    }
}