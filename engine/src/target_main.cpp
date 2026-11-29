#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/TargetCatalog.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "astronomy/PrecessionCalculator.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orbit;

namespace
{
    using Transform = CelestialCoordinateTransform;

    constexpr double ANGULAR_TOLERANCE = 1.0e-9;

    // ====================================
    // 1. 숫자 입력 검증
    // ====================================

    double parseNumber(const std::string& text)
    {
        std::size_t consumed = 0;

        const double value =
            std::stod(text, &consumed);

        if (consumed != text.size() ||
            !std::isfinite(value))
        {
            throw std::invalid_argument(
                "Invalid numeric value: " + text
            );
        }

        return value;
    }

    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    // ====================================
    // 2. 사용 방법
    // ====================================

    void printUsage()
    {
        std::cout
            << "Usage:\n\n"

            << "target_engine <catalog_csv> list\n"

            << "target_engine <catalog_csv> "
            << "find <target_id>\n"

            << "target_engine <catalog_csv> "
            << "search <keyword>\n"

            << "target_engine <catalog_csv> "
            << "filter <target_type>\n"

            << "target_engine <catalog_csv> "
            << "observe <target_id> <utc> "
            << "<latitude_deg> <longitude_deg> "
            << "[minimum_altitude_deg]\n";
    }

    // ====================================
    // 3. 적도 좌표 출력
    // ====================================

    void printEquatorial(
        const EquatorialCoordinates& coordinates
    )
    {
        std::cout << "Right Ascension: ";

        if (coordinates.rightAscensionDefined)
        {
            std::cout
                << coordinates.rightAscensionDeg
                << " deg\n"

                << "Right Ascension Hours: "
                << coordinates.getRightAscensionHours()
                << " h\n";
        }
        else
        {
            std::cout << "UNDEFINED\n";
        }

        std::cout
            << "Declination: "
            << coordinates.declinationDeg
            << " deg\n";
    }

    // ====================================
    // 4. 지평 좌표 출력
    // ====================================

    void printHorizontal(
        const HorizontalCoordinates& coordinates
    )
    {
        std::cout << "Azimuth: ";

        if (coordinates.azimuthDefined)
        {
            std::cout
                << coordinates.azimuthDeg
                << " deg\n";
        }
        else
        {
            std::cout << "UNDEFINED\n";
        }

        std::cout
            << "Altitude: "
            << coordinates.altitudeDeg
            << " deg\n";
    }

    // ====================================
    // 5. 방향 벡터 출력
    // ====================================

    void printVector(
        const std::string& label,
        const Vector3& vector
    )
    {
        std::cout
            << label << ": ("
            << vector.getX() << ", "
            << vector.getY() << ", "
            << vector.getZ() << ")\n";
    }

    // ====================================
    // 6. 개별 천체 정보 출력
    // ====================================

    void printTarget(
        const AstronomicalTarget& target
    )
    {
        std::cout
            << "\n[TARGET INFORMATION]\n"

            << "Target ID: "
            << target.getId() << "\n"

            << "Name: "
            << target.getName() << "\n"

            << "Type: "
            << AstronomicalTarget::typeToString(
                target.getType()
            ) << "\n"

            << "Reference Frame: "
            << AstronomicalTarget::frameToString(
                target.getReferenceFrame()
            ) << "\n";

        printEquatorial(
            target.getCoordinates()
        );
    }

    // ====================================
    // 7. 천체 목록 출력
    // ====================================

    void printTargets(
        const std::vector<AstronomicalTarget>& targets
    )
    {
        std::cout
            << "\n[TARGET LIST]\n\n"
            << std::left

            << std::setw(12) << "ID"
            << std::setw(32) << "NAME"
            << std::setw(20) << "TYPE"
            << std::setw(16) << "FRAME"
            << std::setw(16) << "RA(deg)"
            << std::setw(16) << "DEC(deg)"
            << "\n";

        for (const auto& target : targets)
        {
            const auto& c =
                target.getCoordinates();

            std::cout
                << std::setw(12)
                << target.getId()

                << std::setw(32)
                << target.getName()

                << std::setw(20)
                << AstronomicalTarget::typeToString(
                    target.getType()
                )

                << std::setw(16)
                << AstronomicalTarget::frameToString(
                    target.getReferenceFrame()
                );

            if (c.rightAscensionDefined)
            {
                std::cout
                    << std::setw(16)
                    << c.rightAscensionDeg;
            }
            else
            {
                std::cout
                    << std::setw(16)
                    << "UNDEFINED";
            }

            std::cout
                << std::setw(16)
                << c.declinationDeg
                << "\n";
        }

        std::cout
            << std::right

            << "\nMatched Targets: "
            << targets.size() << "\n";
    }

    // ====================================
    // 8. 카탈로그 통계
    // ====================================

    void printCatalogStatistics(
        const TargetCatalog& catalog
    )
    {
        std::cout
            << "\n[CATALOG STATISTICS]\n"

            << "Total Targets: "
            << catalog.size() << "\n";

        for (const auto type : {
            TargetType::Star,
            TargetType::Galaxy,
            TargetType::Nebula,
            TargetType::OpenCluster,
            TargetType::GlobularCluster,
            TargetType::Other
        })
        {
            std::cout
                << AstronomicalTarget::typeToString(type)
                << ": "
                << catalog.filterByType(type).size()
                << "\n";
        }
    }

    // ====================================
    // 9. 천체 관측 방향 분석
    // ====================================

    void observeTarget(
        const AstronomicalTarget& target,
        const TimeUtils::TimePoint& time,
        double latitudeDeg,
        double longitudeDeg,
        double minimumAltitudeDeg
    )
    {
        // 실제 TargetVisibilityAnalyzer 사용.
        TargetVisibilityConfig config;

        config.minimumAltitudeDeg =
            minimumAltitudeDeg;

        const TargetVisibilityAnalyzer analyzer(
            config
        );

        const auto result =
            analyzer.analyze(
                target,
                latitudeDeg,
                longitudeDeg,
                time
            );

        // ====================================
        // 10. 기본 정보
        // ====================================

        printTarget(target);

        std::cout
            << "\n[OBSERVATION CONFIGURATION]\n"

            << "UTC: "
            << TimeUtils::toISO8601(result.timestamp)
            << "\n"

            << "Latitude: "
            << latitudeDeg << " deg\n"

            << "Longitude: "
            << longitudeDeg << " deg\n"

            << "Julian Date: "
            << TimeUtils::toJulianDate(time)
            << "\n"

            << "Minimum Altitude: "
            << result.minimumAltitudeDeg
            << " deg\n"

            << "ICRS Approximation: "
            << yesNo(result.usedICRSApproximation)
            << "\n";

        // ====================================
        // 11. 세차 보정 결과
        // ====================================

        std::cout
            << "\n[MEAN-OF-DATE COORDINATES]\n";

        printEquatorial(
            result.meanOfDateCoordinates
        );

        std::cout
            << "Precession Angular Shift: "
            << result.precessionShiftDeg
            << " deg\n"

            << "Precession Angular Shift: "
            << result.precessionShiftDeg * 3600.0
            << " arcsec\n";

        // ====================================
        // 12. 항성시
        // ====================================

        std::cout
            << "\n[SIDEREAL TIME]\n"

            << "GMST: "
            << result.sidereal.greenwichMeanDeg
            << " deg\n"

            << "LST: "
            << result.sidereal.localMeanDeg
            << " deg\n"

            << "Hour Angle: ";

        if (
            result.meanOfDateCoordinates
                .rightAscensionDefined
        )
        {
            std::cout
                << Transform::hourAngle(
                    result.sidereal.localMeanDeg,
                    result.meanOfDateCoordinates
                        .rightAscensionDeg
                )
                << " deg\n";
        }
        else
        {
            std::cout << "UNDEFINED\n";
        }

        // ====================================
        // 13. 지평 좌표
        // ====================================

        std::cout
            << "\n[HORIZONTAL COORDINATES]\n";

        printHorizontal(result.horizontal);

        // ====================================
        // 14. 방향 벡터
        // ====================================

        const auto equatorialVector =
            Transform::equatorialToUnitVector(
                result.meanOfDateCoordinates
            );

        const auto enuVector =
            Transform::horizontalToENU(
                result.horizontal
            );

        std::cout
            << "\n[DIRECTION VECTORS]\n";

        printVector(
            "Equatorial XYZ",
            equatorialVector
        );

        printVector(
            "Observer ENU",
            enuVector
        );

        // ====================================
        // 15. 관측 가능 여부
        // ====================================

        std::cout
            << "\n[GEOMETRIC VISIBILITY]\n"

            << "Above Horizon: "
            << yesNo(result.aboveHorizon)
            << "\n"

            << "Meets Minimum Altitude: "
            << yesNo(result.meetsMinimumAltitude)
            << "\n"

            << "Observable: "
            << yesNo(result.isEligible())
            << "\n";

        if (!result.aboveHorizon)
        {
            std::cout
                << "Observation Status: "
                << "AT_OR_BELOW_HORIZON\n";
        }
        else if (!result.meetsMinimumAltitude)
        {
            std::cout
                << "Observation Status: "
                << "BELOW_MINIMUM_ALTITUDE\n";
        }
        else
        {
            std::cout
                << "Observation Status: "
                << "GEOMETRICALLY_OBSERVABLE\n";
        }

        // ====================================
        // 16. 지평 좌표 역변환 검증
        // ====================================

        const auto recovered =
            Transform::horizontalToEquatorial(
                result.horizontal,
                latitudeDeg,
                longitudeDeg,
                time
            );

        const double horizontalError =
            Transform::angularSeparationDeg(
                result.meanOfDateCoordinates,
                recovered
            );

        // ====================================
        // 17. 세차 보정 역변환 검증
        // ====================================

        const auto recoveredJ2000 =
            PrecessionCalculator::dateToJ2000(
                result.meanOfDateCoordinates,
                time
            );

        const double precessionError =
            Transform::angularSeparationDeg(
                result.catalogCoordinates,
                recoveredJ2000
            );

        const bool coordinateAgreement =
            horizontalError <= ANGULAR_TOLERANCE;

        const bool precessionAgreement =
            precessionError <= ANGULAR_TOLERANCE;

        const bool visibilityAgreement =
            result.isEligible() ==
            (
                result.aboveHorizon &&
                result.meetsMinimumAltitude
            );

        const bool passed =
            coordinateAgreement &&
            precessionAgreement &&
            visibilityAgreement;

        // ====================================
        // 18. 검증 결과 출력
        // ====================================

        std::cout
            << "\n[NUMERICAL VALIDATION]\n"

            << std::scientific

            << "Horizontal Round-trip Error: "
            << horizontalError << " deg\n"

            << "Precession Round-trip Error: "
            << precessionError << " deg\n"

            << "Angular Tolerance: "
            << ANGULAR_TOLERANCE << " deg\n"

            << std::fixed

            << "Coordinate Agreement: "
            << (coordinateAgreement ? "PASS" : "FAIL")
            << "\n"

            << "Precession Agreement: "
            << (precessionAgreement ? "PASS" : "FAIL")
            << "\n"

            << "Visibility Agreement: "
            << (visibilityAgreement ? "PASS" : "FAIL")
            << "\n"

            << "Overall Validation: "
            << (passed ? "PASS" : "FAIL")
            << "\n";

        std::cout
            << "\nNOTE: Geometric visibility only.\n"

            << "Precession model: IAU 1976.\n"

            << "UTC is approximated as UT1 and TT.\n"

            << "ICRS is approximated as J2000 "
            << "mean coordinates.\n"

            << "Proper motion, nutation, aberration, "
            << "parallax and refraction are omitted.\n"

            << "Round-trip validation measures numerical "
            << "consistency, not absolute astronomical "
            << "accuracy.\n";

        if (!passed)
        {
            throw std::runtime_error(
                "Observation validation failed"
            );
        }
    }
}

// ====================================
// 19. Main
// ====================================

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(8);

        if (argc == 2 &&
            std::string(argv[1]) == "--help")
        {
            printUsage();
            return 0;
        }

        if (argc < 3)
        {
            printUsage();
            return 1;
        }

        const std::string catalogPath =
            argv[1];

        const std::string command =
            argv[2];

        const auto catalog =
            TargetCatalogParser::loadFromFile(
                catalogPath
            );

        if (catalog.empty())
        {
            throw std::runtime_error(
                "Empty target catalog"
            );
        }

        std::cout
            << "====================================\n"
            << "       ORBIT Lab - Phase 5\n"
            << "       Astronomical Target Engine\n"
            << "====================================\n\n"

            << "Catalog: "
            << catalogPath << "\n"

            << "Loaded Targets: "
            << catalog.size() << "\n"

            << "Command: "
            << command << "\n";

        // ====================================
        // 20. 전체 목록
        // ====================================

        if (command == "list")
        {
            if (argc != 3)
            {
                throw std::invalid_argument(
                    "Invalid list arguments"
                );
            }

            printTargets(
                catalog.getTargets()
            );

            printCatalogStatistics(catalog);
        }

        // ====================================
        // 21. ID 검색
        // ====================================

        else if (command == "find")
        {
            if (argc != 4)
            {
                throw std::invalid_argument(
                    "find requires a target ID"
                );
            }

            printTarget(
                catalog.getById(argv[3])
            );
        }

        // ====================================
        // 22. 이름 검색
        // ====================================

        else if (command == "search")
        {
            if (argc != 4)
            {
                throw std::invalid_argument(
                    "search requires a keyword"
                );
            }

            printTargets(
                catalog.searchByName(argv[3])
            );
        }

        // ====================================
        // 23. 종류별 검색
        // ====================================

        else if (command == "filter")
        {
            if (argc != 4)
            {
                throw std::invalid_argument(
                    "filter requires a target type"
                );
            }

            printTargets(
                catalog.filterByType(
                    AstronomicalTarget::parseType(
                        argv[3]
                    )
                )
            );
        }

        // ====================================
        // 24. 천체 관측
        // ====================================

        else if (command == "observe")
        {
            if (argc < 7 || argc > 8)
            {
                throw std::invalid_argument(
                    "Invalid observe arguments"
                );
            }

            const auto& target =
                catalog.getById(argv[3]);

            const auto time =
                TimeUtils::parseISO8601(argv[4]);

            const double latitude =
                parseNumber(argv[5]);

            const double longitude =
                parseNumber(argv[6]);

            const double minimumAltitude =
                argc == 8
                    ? parseNumber(argv[7])
                    : 20.0;

            observeTarget(
                target,
                time,
                latitude,
                longitude,
                minimumAltitude
            );
        }

        else
        {
            throw std::invalid_argument(
                "Unknown command: " + command
            );
        }

        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr
            << "[ERROR] "
            << error.what() << "\n";

        return 1;
    }
}