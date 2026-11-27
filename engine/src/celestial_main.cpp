#include "astronomy/CelestialCoordinates.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include "core/TimeUtils.hpp"
#include "core/Vector3.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace orbit;

namespace
{
    using Transform = CelestialCoordinateTransform;

    constexpr double ANGULAR_TOLERANCE = 1.0e-9;
    constexpr double NORM_TOLERANCE = 1.0e-12;
    constexpr double HORIZON_EPSILON = 1.0e-10;

    // 숫자 입력 검증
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

    // 프로그램 사용 방법
    void printUsage()
    {
        std::cout
            << "Usage:\n"
            << "celestial_engine "
            << "<utc> "
            << "<latitude_deg> "
            << "<longitude_deg> "
            << "<ra> "
            << "<declination_deg> "
            << "[degrees|hours]\n";
    }

    // 벡터 크기 계산
    double vectorNorm(const Vector3& vector)
    {
        return std::hypot(
            vector.getX(),
            vector.getY(),
            vector.getZ()
        );
    }

    // 벡터 출력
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

    // 적도 좌표 출력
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

    // 지평 좌표 출력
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
            std::cout
                << "UNDEFINED (zenith or nadir)\n";
        }

        std::cout
            << "Altitude: "
            << coordinates.altitudeDeg
            << " deg\n"

            << "Geometric Horizon Status: ";

        if (std::abs(coordinates.altitudeDeg) <=
            HORIZON_EPSILON)
        {
            std::cout << "ON_HORIZON\n";
        }
        else if (coordinates.isAboveHorizon())
        {
            std::cout << "ABOVE_HORIZON\n";
        }
        else
        {
            std::cout << "BELOW_HORIZON\n";
        }
    }
}

// ====================================
// Main
// ====================================

int main(int argc, char* argv[])
{
    try
    {
        std::cout
            << std::fixed
            << std::setprecision(10);

        if (argc == 2 &&
            std::string(argv[1]) == "--help")
        {
            printUsage();

            return 0;
        }

        if (argc < 6 || argc > 7)
        {
            printUsage();

            return 1;
        }

        // ====================================
        // 1. 입력 데이터
        // ====================================

        const auto time =
            TimeUtils::parseISO8601(argv[1]);

        const double latitude =
            parseNumber(argv[2]);

        const double longitude =
            parseNumber(argv[3]);

        const double inputRA =
            parseNumber(argv[4]);

        const double declination =
            parseNumber(argv[5]);

        const std::string unit =
            argc == 7 ? argv[6] : "degrees";

        double ra = 0.0;

        if (unit == "degrees")
        {
            ra = Transform::normalizeDegrees(inputRA);
        }
        else if (unit == "hours")
        {
            ra = Transform::hoursToDegrees(inputRA);
        }
        else
        {
            throw std::invalid_argument(
                "RA unit must be degrees or hours"
            );
        }

        const EquatorialCoordinates target{
            ra,
            declination,
            std::abs(declination) != 90.0
        };

        // ====================================
        // 2. 항성시 계산
        // ====================================

        const auto sidereal =
            Transform::calculateSiderealTime(
                time,
                longitude
            );

        // ====================================
        // 3. 정방향 좌표 변환
        // ====================================

        const auto horizontal =
            Transform::equatorialToHorizontal(
                target,
                latitude,
                longitude,
                time
            );

        // ====================================
        // 4. 역방향 좌표 변환
        // ====================================

        const auto recovered =
            Transform::horizontalToEquatorial(
                horizontal,
                latitude,
                longitude,
                time
            );

        // ====================================
        // 5. 방향 벡터
        // ====================================

        const auto equatorialVector =
            Transform::equatorialToUnitVector(
                target
            );

        const auto enuVector =
            Transform::horizontalToENU(
                horizontal
            );

        const auto recoveredVector =
            Transform::equatorialToUnitVector(
                recovered
            );

        // ====================================
        // 6. 수치 정확성 검증
        // ====================================

        const double angularError =
            Transform::angularSeparationDeg(
                equatorialVector,
                recoveredVector
            );

        const double declinationError =
            std::abs(
                target.declinationDeg -
                recovered.declinationDeg
            );

        const double equatorialNorm =
            vectorNorm(equatorialVector);

        const double enuNorm =
            vectorNorm(enuVector);

        const bool directionAgreement =
            angularError <= ANGULAR_TOLERANCE;

        const bool unitVectorAgreement =
            std::abs(equatorialNorm - 1.0)
                <= NORM_TOLERANCE &&

            std::abs(enuNorm - 1.0)
                <= NORM_TOLERANCE;

        const bool passed =
            directionAgreement &&
            unitVectorAgreement;

        // ====================================
        // 7. 설정 출력
        // ====================================

        std::cout
            << "====================================\n"
            << "       ORBIT Lab - Phase 5\n"
            << "       Celestial Coordinate System\n"
            << "====================================\n\n"

            << "[CONFIGURATION]\n"

            << "UTC: "
            << TimeUtils::toISO8601(time)
            << "\n"

            << "Latitude: "
            << latitude << " deg\n"

            << "Longitude: "
            << longitude << " deg\n"

            << "Julian Date: "
            << TimeUtils::toJulianDate(time)
            << "\n"

            << "Input RA Unit: "
            << unit << "\n"

            << "Model: Approximate Mean-of-Date\n"

            << "Atmospheric Refraction: Disabled\n";

        // ====================================
        // 8. 적도 좌표 출력
        // ====================================

        std::cout
            << "\n[EQUATORIAL COORDINATES]\n";

        printEquatorial(target);

        // ====================================
        // 9. 항성시 출력
        // ====================================

        std::cout
            << "\n[SIDEREAL TIME]\n"

            << "GMST: "
            << sidereal.greenwichMeanDeg
            << " deg\n"

            << "GMST Hours: "
            << sidereal.getGreenwichMeanHours()
            << " h\n"

            << "LST: "
            << sidereal.localMeanDeg
            << " deg\n"

            << "LST Hours: "
            << sidereal.getLocalMeanHours()
            << " h\n"

            << "Hour Angle: ";

        if (target.rightAscensionDefined)
        {
            std::cout
                << Transform::hourAngle(
                    sidereal.localMeanDeg,
                    target.rightAscensionDeg
                )
                << " deg\n";
        }
        else
        {
            std::cout << "UNDEFINED\n";
        }

        // ====================================
        // 10. 지평 좌표 출력
        // ====================================

        std::cout
            << "\n[HORIZONTAL COORDINATES]\n";

        printHorizontal(horizontal);

        // ====================================
        // 11. 방향 벡터 출력
        // ====================================

        std::cout
            << "\n[DIRECTION VECTORS]\n";

        printVector(
            "Equatorial XYZ",
            equatorialVector
        );

        printVector(
            "Local ENU",
            enuVector
        );

        std::cout
            << "Equatorial Norm: "
            << equatorialNorm << "\n"

            << "ENU Norm: "
            << enuNorm << "\n";

        // ====================================
        // 12. 역변환 결과 출력
        // ====================================

        std::cout
            << "\n[RECOVERED EQUATORIAL]\n";

        printEquatorial(recovered);

        // ====================================
        // 13. 수치 정확성 출력
        // ====================================

        std::cout
            << "\n[NUMERICAL VALIDATION]\n"

            << std::scientific

            << "Angular Round-trip Error: "
            << angularError << " deg\n"

            << "Declination Error: "
            << declinationError << " deg\n"

            << "Angular Tolerance: "
            << ANGULAR_TOLERANCE << " deg\n"

            << std::fixed

            << "Direction Agreement: "
            << (directionAgreement ? "PASS" : "FAIL")
            << "\n"

            << "Unit Vector Agreement: "
            << (unitVectorAgreement ? "PASS" : "FAIL")
            << "\n";

        // ====================================
        // 14. 최종 결과
        // ====================================

        std::cout
            << "\n====================================\n"
            << "       FINAL VALIDATION\n"
            << "====================================\n"

            << "Overall Validation: "
            << (passed ? "PASS" : "FAIL")
            << "\n"

            << "\nNOTE: UTC is approximated as UT1.\n"

            << "Input RA and Dec must use the "
            << "compatible mean-of-date frame.\n"

            << "Precession, nutation, refraction, "
            << "aberration and parallax corrections "
            << "are not performed.\n"

            << "TEME and J2000/ICRS are not identical.\n"

            << "Round-trip validation measures numerical "
            << "consistency, not absolute astronomical "
            << "accuracy.\n";

        return passed ? 0 : 1;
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