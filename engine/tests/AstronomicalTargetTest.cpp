#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/TargetCatalog.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orbit;

namespace
{
    using Transform = CelestialCoordinateTransform;

    constexpr double EPSILON = 1.0e-9;

    bool nearlyEqual(
        double actual,
        double expected,
        double tolerance = EPSILON
    )
    {
        return
            std::isfinite(actual) &&
            std::abs(actual - expected) <= tolerance;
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
    std::size_t total = 0;
    std::size_t passed = 0;

    const auto check =
        [&](const char* name, bool success)
        {
            ++total;

            if (success)
            {
                ++passed;
            }

            std::cout
                << "[" << name << "] "
                << (success ? "PASS" : "FAIL")
                << "\n";
        };

    try
    {
        // ====================================
        // 1. 테스트용 천체 생성
        // 실제 관측 정밀도를 평가하는 데이터가 아닌
        // 카탈로그 기능 검증용 근사 좌표.
        // ====================================

        const AstronomicalTarget m31(
            "M31",
            "Andromeda Galaxy",
            TargetType::Galaxy,
            TargetReferenceFrame::ICRS,
            {10.6847, 41.2690, true}
        );

        const AstronomicalTarget m42(
            "M42",
            "Orion Nebula",
            TargetType::Nebula,
            TargetReferenceFrame::ICRS,
            {83.8221, -5.3911, true}
        );

        const AstronomicalTarget m45(
            "M45",
            "Pleiades",
            TargetType::OpenCluster,
            TargetReferenceFrame::ICRS,
            {56.75, 24.1167, true}
        );

        const AstronomicalTarget m13(
            "M13",
            "Hercules Globular Cluster",
            TargetType::GlobularCluster,
            TargetReferenceFrame::ICRS,
            {250.4235, 36.4613, true}
        );

        // ====================================
        // 2. 천체 기본 정보
        // ====================================

        check(
            "TARGET IDENTITY",

            m31.getId() == "M31" &&

            m31.getName() == "Andromeda Galaxy" &&

            m31.getType() == TargetType::Galaxy &&

            m31.getReferenceFrame() ==
                TargetReferenceFrame::ICRS
        );

        // ====================================
        // 3. 좌표 보존
        // ====================================

        check(
            "TARGET COORDINATES",

            nearlyEqual(
                m31.getCoordinates()
                    .rightAscensionDeg,
                10.6847
            ) &&

            nearlyEqual(
                m31.getCoordinates()
                    .declinationDeg,
                41.2690
            )
        );

        // ====================================
        // 4. 적경 정규화
        // ====================================

        const AstronomicalTarget wrapped(
            "WRAPPED",
            "Wrapped RA",
            TargetType::Other,
            TargetReferenceFrame::J2000Mean,
            {370.0, 20.0, true}
        );

        check(
            "RA NORMALIZATION",

            nearlyEqual(
                wrapped.getCoordinates()
                    .rightAscensionDeg,
                10.0
            )
        );

        // ====================================
        // 5. 음수 적경 처리
        // ====================================

        const AstronomicalTarget negativeRA(
            "NEGATIVE_RA",
            "Negative RA",
            TargetType::Other,
            TargetReferenceFrame::J2000Mean,
            {-10.0, 20.0, true}
        );

        check(
            "NEGATIVE RA NORMALIZATION",

            nearlyEqual(
                negativeRA.getCoordinates()
                    .rightAscensionDeg,
                350.0
            )
        );

        // ====================================
        // 6. 천구 극점 처리
        // ====================================

        const AstronomicalTarget pole(
            "NCP",
            "North Celestial Pole",
            TargetType::Other,
            TargetReferenceFrame::J2000Mean,
            {123.0, 90.0, true}
        );

        check(
            "CELESTIAL POLE",

            !pole.getCoordinates()
                .rightAscensionDefined &&

            pole.getCoordinates()
                .rightAscensionDeg == 0.0 &&

            pole.getCoordinates()
                .declinationDeg == 90.0
        );

        // ====================================
        // 7. 종류 Enum 변환
        // ====================================

        bool typesValid = true;

        const std::vector<TargetType> types{
            TargetType::Star,
            TargetType::Galaxy,
            TargetType::Nebula,
            TargetType::OpenCluster,
            TargetType::GlobularCluster,
            TargetType::Other
        };

        for (const auto type : types)
        {
            const auto name =
                AstronomicalTarget::typeToString(type);

            if (AstronomicalTarget::parseType(name)
                != type)
            {
                typesValid = false;
            }
        }

        check(
            "TARGET TYPE ROUND TRIP",
            typesValid
        );

        // ====================================
        // 8. 좌표계 Enum 변환
        // ====================================

        bool framesValid = true;

        for (const auto frame : {
            TargetReferenceFrame::J2000Mean,
            TargetReferenceFrame::ICRS
        })
        {
            const auto name =
                AstronomicalTarget::frameToString(
                    frame
                );

            if (AstronomicalTarget::parseFrame(name)
                != frame)
            {
                framesValid = false;
            }
        }

        check(
            "REFERENCE FRAME ROUND TRIP",
            framesValid
        );

        // ====================================
        // 9. 빈 카탈로그
        // ====================================

        TargetCatalog catalog;

        check(
            "EMPTY CATALOG",

            catalog.empty() &&

            catalog.size() == 0 &&

            !catalog.contains("M31") &&

            !catalog.findById("M31").has_value()
        );

        // ====================================
        // 10. 천체 등록
        // ====================================

        catalog.add(m31);
        catalog.add(m42);
        catalog.add(m45);
        catalog.add(m13);

        check(
            "CATALOG INSERTION",

            !catalog.empty() &&

            catalog.size() == 4 &&

            catalog.getTargets().size() == 4
        );

        // ====================================
        // 11. ID 조회
        // ====================================

        check(
            "TARGET ID LOOKUP",

            catalog.contains("M31") &&

            catalog.getById("M31").getName()
                == "Andromeda Galaxy"
        );

        // ====================================
        // 12. 대소문자 구분 없는 ID 조회
        // ====================================

        check(
            "CASE INSENSITIVE LOOKUP",

            catalog.contains("m42") &&

            catalog.getById("m42").getId()
                == "M42"
        );

        // ====================================
        // 13. Optional 조회
        // ====================================

        const auto found =
            catalog.findById("M45");

        check(
            "OPTIONAL LOOKUP",

            found.has_value() &&

            found->getName() == "Pleiades"
        );

        // ====================================
        // 14. 존재하지 않는 천체 조회
        // ====================================

        check(
            "MISSING TARGET",

            !catalog.contains("UNKNOWN") &&

            !catalog.findById(
                "UNKNOWN"
            ).has_value() &&

            rejects<std::out_of_range>(
                [&]
                {
                    catalog.getById("UNKNOWN");
                }
            )
        );

        // ====================================
        // 15. 이름 검색
        // ====================================

        const auto search =
            catalog.searchByName("orion");

        check(
            "NAME SEARCH",

            search.size() == 1 &&

            search.front().getId() == "M42"
        );

        // ====================================
        // 16. 종류별 검색
        // ====================================

        const auto galaxies =
            catalog.filterByType(
                TargetType::Galaxy
            );

        const auto clusters =
            catalog.filterByType(
                TargetType::OpenCluster
            );

        check(
            "TYPE FILTER",

            galaxies.size() == 1 &&

            galaxies.front().getId() == "M31" &&

            clusters.size() == 1 &&

            clusters.front().getId() == "M45"
        );

        // ====================================
        // 17. 중복 ID 거부
        // ====================================

        check(
            "DUPLICATE ID REJECTED",

            rejects<std::invalid_argument>(
                [&]
                {
                    catalog.add(m31);
                }
            ) &&

            catalog.size() == 4
        );

        // ====================================
        // 18. 대소문자 중복 ID 거부
        // ====================================

        const AstronomicalTarget duplicate(
            "m31",
            "Duplicate Target",
            TargetType::Other,
            TargetReferenceFrame::J2000Mean,
            {10.0, 20.0, true}
        );

        check(
            "CASE INSENSITIVE DUPLICATE",

            rejects<std::invalid_argument>(
                [&]
                {
                    catalog.add(duplicate);
                }
            ) &&

            catalog.size() == 4
        );

        // ====================================
        // 19. 잘못된 ID 거부
        // ====================================

        check(
            "INVALID ID",

            rejects<std::invalid_argument>(
                []
                {
                    const AstronomicalTarget invalid(
                        "M 31",
                        "Invalid Target",
                        TargetType::Galaxy,
                        TargetReferenceFrame::ICRS,
                        {10.0, 20.0, true}
                    );

                    (void)invalid;
                }
            )
        );

        // ====================================
        // 20. 비어 있는 이름 거부
        // ====================================

        check(
            "INVALID NAME",

            rejects<std::invalid_argument>(
                []
                {
                    const AstronomicalTarget invalid(
                        "TEST",
                        "   ",
                        TargetType::Other,
                        TargetReferenceFrame::J2000Mean,
                        {10.0, 20.0, true}
                    );

                    (void)invalid;
                }
            )
        );

        // ====================================
        // 21. 잘못된 적위 거부
        // ====================================

        check(
            "INVALID DECLINATION",

            rejects<std::invalid_argument>(
                []
                {
                    const AstronomicalTarget invalid(
                        "TEST",
                        "Invalid Declination",
                        TargetType::Other,
                        TargetReferenceFrame::J2000Mean,
                        {10.0, 91.0, true}
                    );

                    (void)invalid;
                }
            )
        );

        // ====================================
        // 22. 비정상 부동소수점 입력 거부
        // ====================================

        check(
            "NON FINITE COORDINATES",

            rejects<std::invalid_argument>(
                []
                {
                    const AstronomicalTarget invalid(
                        "TEST",
                        "Invalid Coordinates",
                        TargetType::Other,
                        TargetReferenceFrame::J2000Mean,
                        {
                            std::numeric_limits<double>
                                ::quiet_NaN(),
                            20.0,
                            true
                        }
                    );

                    (void)invalid;
                }
            )
        );

        // ====================================
        // 23. 잘못된 천체 종류 및 좌표계 거부
        // ====================================

        check(
            "INVALID TYPE AND FRAME",

            rejects<std::invalid_argument>(
                []
                {
                    AstronomicalTarget::parseType(
                        "UNKNOWN_TYPE"
                    );
                }
            ) &&

            rejects<std::invalid_argument>(
                []
                {
                    AstronomicalTarget::parseFrame(
                        "UNKNOWN_FRAME"
                    );
                }
            )
        );

        // ====================================
        // 24. 카탈로그 인덱스 일관성
        // ====================================

        TargetCatalog largeCatalog;

        constexpr int TARGET_COUNT = 1000;

        for (int i = 0; i < TARGET_COUNT; ++i)
        {
            const AstronomicalTarget target(
                "TEST_" + std::to_string(i),
                "Synthetic Target " +
                    std::to_string(i),
                TargetType::Other,
                TargetReferenceFrame::J2000Mean,
                {
                    static_cast<double>(i % 360),
                    20.0,
                    true
                }
            );

            largeCatalog.add(target);
        }

        bool indexValid =
            largeCatalog.size() == TARGET_COUNT;

        for (int i = 0; i < TARGET_COUNT; ++i)
        {
            const std::string id =
                "TEST_" + std::to_string(i);

            const auto target =
                largeCatalog.findById(id);

            if (!target ||
                target->getId() != id ||
                !nearlyEqual(
                    target->getCoordinates()
                        .rightAscensionDeg,
                    static_cast<double>(i % 360)
                ))
            {
                indexValid = false;
                break;
            }
        }

        check(
            "CATALOG INDEX CONSISTENCY",
            indexValid
        );

        // ====================================
        // 25. 조회한 복사본의 수명 검증
        // ====================================

        const auto saved =
            largeCatalog.findById("TEST_0");

        largeCatalog.add(
            AstronomicalTarget(
                "EXTRA",
                "Additional Target",
                TargetType::Other,
                TargetReferenceFrame::J2000Mean,
                {10.0, 20.0, true}
            )
        );

        check(
            "LOOKUP COPY LIFETIME",

            saved.has_value() &&

            saved->getId() == "TEST_0" &&

            largeCatalog.size() == 1001
        );

        // ====================================
        // 26. Step 31 좌표 변환 연동
        //
        // J2000 시각에 J2000 평균 좌표를 사용하므로
        // 별도의 세차 보정이 필요 없는 기준 사례.
        // ====================================

        const auto j2000 =
            TimeUtils::parseISO8601(
                "2000-01-01T12:00:00Z"
            );

        const AstronomicalTarget zenith(
            "ZENITH",
            "Zenith Test Target",
            TargetType::Other,
            TargetReferenceFrame::J2000Mean,
            {280.46061837, 0.0, true}
        );

        const auto horizontal =
            Transform::equatorialToHorizontal(
                zenith.getCoordinates(),
                0.0,
                0.0,
                j2000
            );

        check(
            "CELESTIAL TRANSFORM INTEGRATION",

            nearlyEqual(
                horizontal.altitudeDeg,
                90.0
            ) &&

            !horizontal.azimuthDefined
        );

        // ====================================
        // 27. 천체 방향 벡터 검증
        // ====================================

        bool vectorsValid = true;

        double maxNormError = 0.0;

        for (const auto& target :
             catalog.getTargets())
        {
            const auto direction =
                Transform::equatorialToUnitVector(
                    target.getCoordinates()
                );

            const double norm =
                std::hypot(
                    direction.getX(),
                    direction.getY(),
                    direction.getZ()
                );

            const double error =
                std::abs(norm - 1.0);

            maxNormError =
                std::max(maxNormError, error);

            if (error > 1.0e-12)
            {
                vectorsValid = false;
            }
        }

        check(
            "TARGET UNIT VECTORS",
            vectorsValid
        );

        // ====================================
        // 28. 결과 출력
        // ====================================

        std::cout
            << "\n[CATALOG STATISTICS]\n"

            << "Sample Targets: "
            << catalog.size() << "\n"

            << "Synthetic Targets: "
            << largeCatalog.size() << "\n"

            << std::scientific
            << std::setprecision(10)

            << "Max Unit Vector Norm Error: "
            << maxNormError << "\n"

            << "\n====================================\n"
            << "       ASTRONOMICAL TARGET TEST\n"
            << "====================================\n"

            << "Passed: "
            << passed << " / " << total << "\n";

        return passed == total ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what() << "\n";

        return 1;
    }
}