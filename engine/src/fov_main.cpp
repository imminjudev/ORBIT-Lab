#include "astronomy/FieldOfView.hpp"
#include "astronomy/Telescope.hpp"
#include "astronomy/TelescopePointing.hpp"
#include "astronomy/FOVGeometry.hpp"
#include "astronomy/FOVContainmentResult.hpp"
#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"

#include "core/TimeUtils.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace orbit;

namespace
{
    // ====================================
    // 1. CLI 사용 방법
    // ====================================

    void printUsage()
    {
        std::cout
            << "ORBIT-Lab Telescope FOV Engine\n\n"

            << "Usage:\n\n"

            << "  fov_engine circular "
            << "<diameter> <centerRA> <centerDec> "
            << "<targetRA> <targetDec> [PA]\n\n"

            << "  fov_engine rectangular "
            << "<width> <height> "
            << "<centerRA> <centerDec> "
            << "<targetRA> <targetDec> [PA]\n\n"

            << "  fov_engine track "
            << "<catalogRA> <catalogDec> "
            << "<UTC> <latitude> <longitude> [PA]\n\n"

            << "All angles are in degrees.\n"

            << "FOV dimensions are full angles.\n"

            << "PA is measured from celestial north "
            << "toward east.\n"

            << "Circular and rectangular commands "
            << "require mean-of-date coordinates.\n"

            << "Track assumes ICRS catalog coordinates.\n"

            << "Track uses a minimum altitude "
            << "of 20 degrees.\n";
    }

    // ====================================
    // 2. 숫자 입력 파싱
    // ====================================

    double parseDouble(
        const std::string& text,
        const std::string& argumentName
    )
    {
        std::size_t processedCharacters = 0;

        double value = 0.0;

        try
        {
            value = std::stod(
                text,
                &processedCharacters
            );
        }
        catch (const std::exception&)
        {
            throw std::invalid_argument(
                "Invalid numeric argument: " +
                argumentName
            );
        }

        if (
            processedCharacters != text.size() ||
            !std::isfinite(value)
        )
        {
            throw std::invalid_argument(
                "Invalid numeric argument: " +
                argumentName
            );
        }

        return value;
    }

    // ====================================
    // 3. 열거형 문자열 변환
    // ====================================

    std::string shapeToString(FOVShape shape)
    {
        switch (shape)
        {
        case FOVShape::Circular:
            return "CIRCULAR";

        case FOVShape::Rectangular:
            return "RECTANGULAR";
        }

        return "UNKNOWN";
    }

    std::string statusToString(
        FOVContainmentStatus status
    )
    {
        switch (status)
        {
        case FOVContainmentStatus::Inside:
            return "INSIDE";

        case FOVContainmentStatus::Boundary:
            return "BOUNDARY";

        case FOVContainmentStatus::Outside:
            return "OUTSIDE";
        }

        return "UNKNOWN";
    }

    const char* yesNo(bool value)
    {
        return value ? "YES" : "NO";
    }

    // ====================================
    // 4. 망원경 시야 정보 출력
    // ====================================

    void printFieldOfView(
        const FieldOfView& fieldOfView
    )
    {
        std::cout
            << "[Field of View]\n"

            << "Shape              : "
            << shapeToString(
                fieldOfView.getShape()
            )
            << '\n'

            << "Full width         : "
            << fieldOfView.getWidthDeg()
            << " deg\n"

            << "Full height        : "
            << fieldOfView.getHeightDeg()
            << " deg\n"

            << "Half width         : "
            << fieldOfView.getHalfWidthDeg()
            << " deg\n"

            << "Half height        : "
            << fieldOfView.getHalfHeightDeg()
            << " deg\n";

        if (fieldOfView.isCircular())
        {
            std::cout
                << "Radius             : "
                << fieldOfView.getRadiusDeg()
                << " deg\n";
        }

        std::cout << '\n';
    }

    // ====================================
    // 5. 망원경 방향 정보 출력
    // ====================================

    void printPointing(
        const TelescopePointing& pointing
    )
    {
        const auto& coordinates =
            pointing.getCenterCoordinates();

        const Vector3 direction =
            pointing.getCenterDirection();

        std::cout
            << "[Telescope Pointing]\n"
            << "Reference frame    : "
            << "Mean Equatorial of Date\n"

            << "Right ascension    : ";

        if (coordinates.rightAscensionDefined)
        {
            std::cout
                << coordinates.rightAscensionDeg
                << " deg\n";
        }
        else
        {
            std::cout << "UNDEFINED (Pole)\n";
        }

        std::cout
            << "Declination        : "
            << coordinates.declinationDeg
            << " deg\n"

            << "Position angle     : "
            << pointing.getPositionAngleDeg()
            << " deg\n"

            << "Center direction X : "
            << direction.getX()
            << '\n'

            << "Center direction Y : "
            << direction.getY()
            << '\n'

            << "Center direction Z : "
            << direction.getZ()
            << "\n\n";
    }

    // ====================================
    // 6. FOV 분석 결과 출력
    // ====================================

    void printResult(
        const FOVContainmentResult& result
    )
    {
        std::cout
            << "[Containment Result]\n"

            << "Status             : "
            << statusToString(result.status)
            << '\n'

            << "Contained          : "
            << yesNo(result.isContained())
            << '\n'

            << "In front           : "
            << yesNo(result.inFront)
            << '\n'

            << "Angular separation : "
            << result.angularSeparationDeg
            << " deg\n"

            << "Forward dot        : "
            << result.forwardDot
            << '\n'

            << "Signed margin      : "
            << result.signedMarginDeg
            << " deg\n"

            << "Boundary tolerance : "
            << std::scientific
            << result.effectiveToleranceDeg
            << " deg\n"

            << std::fixed;

        if (result.projectedCoordinates.has_value())
        {
            const auto& projected =
                result.projectedCoordinates.value();

            std::cout
                << "\n[Gnomonic Projection]\n"

                << "Projected X        : "
                << projected.x
                << '\n'

                << "Projected Y        : "
                << projected.y
                << '\n'

                << "Horizontal offset  : "
                << projected.horizontalOffsetDeg
                << " deg\n"

                << "Vertical offset    : "
                << projected.verticalOffsetDeg
                << " deg\n";
        }
        else
        {
            std::cout
                << "\n[Gnomonic Projection]\n"
                << "Projection is undefined.\n";
        }
    }

    // ====================================
    // 7. 원형 FOV 명령
    // ====================================

    void runCircular(
        int argc,
        char* argv[]
    )
    {
        if (argc != 7 && argc != 8)
        {
            throw std::invalid_argument(
                "Invalid circular command arguments."
            );
        }

        const double diameterDeg =
            parseDouble(argv[2], "diameter");

        const double centerRA =
            parseDouble(argv[3], "centerRA");

        const double centerDec =
            parseDouble(argv[4], "centerDec");

        const double targetRA =
            parseDouble(argv[5], "targetRA");

        const double targetDec =
            parseDouble(argv[6], "targetDec");

        const double positionAngleDeg =
            argc == 8
                ? parseDouble(argv[7], "PA")
                : 0.0;

        const FieldOfView fieldOfView =
            FieldOfView::circular(diameterDeg);

        const TelescopePointing pointing(
            EquatorialCoordinates{
                centerRA,
                centerDec,
                true
            },
            positionAngleDeg
        );

        const EquatorialCoordinates target{
            targetRA,
            targetDec,
            true
        };

        const auto result =
            FOVGeometry::evaluate(
                fieldOfView,
                pointing,
                target
            );

        printFieldOfView(fieldOfView);
        printPointing(pointing);
        printResult(result);
    }

    // ====================================
    // 8. 직사각형 FOV 명령
    // ====================================

    void runRectangular(
        int argc,
        char* argv[]
    )
    {
        if (argc != 8 && argc != 9)
        {
            throw std::invalid_argument(
                "Invalid rectangular command arguments."
            );
        }

        const double widthDeg =
            parseDouble(argv[2], "width");

        const double heightDeg =
            parseDouble(argv[3], "height");

        const double centerRA =
            parseDouble(argv[4], "centerRA");

        const double centerDec =
            parseDouble(argv[5], "centerDec");

        const double targetRA =
            parseDouble(argv[6], "targetRA");

        const double targetDec =
            parseDouble(argv[7], "targetDec");

        const double positionAngleDeg =
            argc == 9
                ? parseDouble(argv[8], "PA")
                : 0.0;

        const FieldOfView fieldOfView =
            FieldOfView::rectangular(
                widthDeg,
                heightDeg
            );

        const TelescopePointing pointing(
            EquatorialCoordinates{
                centerRA,
                centerDec,
                true
            },
            positionAngleDeg
        );

        const EquatorialCoordinates target{
            targetRA,
            targetDec,
            true
        };

        const auto result =
            FOVGeometry::evaluate(
                fieldOfView,
                pointing,
                target
            );

        printFieldOfView(fieldOfView);
        printPointing(pointing);
        printResult(result);
    }

    // ====================================
    // 9. 천체 추적 명령
    // ====================================

    void runTrack(
        int argc,
        char* argv[]
    )
    {
        if (argc != 7 && argc != 8)
        {
            throw std::invalid_argument(
                "Invalid track command arguments."
            );
        }

        const double catalogRA =
            parseDouble(argv[2], "catalogRA");

        const double catalogDec =
            parseDouble(argv[3], "catalogDec");

        const auto time =
            TimeUtils::parseISO8601(argv[4]);

        const double latitudeDeg =
            parseDouble(argv[5], "latitude");

        const double longitudeDeg =
            parseDouble(argv[6], "longitude");

        const double positionAngleDeg =
            argc == 8
                ? parseDouble(argv[7], "PA")
                : 0.0;

        const AstronomicalTarget target(
            "CLI-TARGET",
            "Custom Astronomical Target",
            TargetType::Other,
            TargetReferenceFrame::ICRS,
            EquatorialCoordinates{
                catalogRA,
                catalogDec,
                true
            }
        );

        TargetVisibilityConfig config;

        config.minimumAltitudeDeg = 20.0;

        const TargetVisibilityAnalyzer analyzer(
            config
        );

        // 관측 시점의 세차 보정 및 지평 좌표 계산
        const auto visibility =
            analyzer.analyze(
                target,
                latitudeDeg,
                longitudeDeg,
                time
            );

        // 기존 분석 결과를 재사용하여
        // 중복 세차 계산을 방지한다.
        const auto pointing =
            TelescopePointing::fromVisibility(
                visibility,
                positionAngleDeg
            );

        const auto horizontal =
            visibility.horizontal;

        std::cout
            << "[Target Tracking]\n"

            << "UTC                : "
            << TimeUtils::toISO8601(time)
            << '\n'

            << "Observer latitude  : "
            << latitudeDeg
            << " deg\n"

            << "Observer longitude : "
            << longitudeDeg
            << " deg\n"

            << "Catalog frame      : ICRS\n"

            << "Catalog RA         : "
            << catalogRA
            << " deg\n"

            << "Catalog Dec        : "
            << catalogDec
            << " deg\n"

            << "Precession shift   : "
            << visibility.precessionShiftDeg
            << " deg\n"

            << "ICRS approximation : "
            << yesNo(
                visibility.usedICRSApproximation
            )
            << "\n\n";

        printPointing(pointing);

        std::cout
            << "[Horizontal Coordinates]\n"

            << "Azimuth            : ";

        if (horizontal.azimuthDefined)
        {
            std::cout
                << horizontal.azimuthDeg
                << " deg\n";
        }
        else
        {
            std::cout << "UNDEFINED\n";
        }

        std::cout
            << "Altitude           : "
            << horizontal.altitudeDeg
            << " deg\n"

            << "Above horizon      : "
            << yesNo(visibility.aboveHorizon)
            << '\n'

            << "Minimum altitude   : "
            << visibility.minimumAltitudeDeg
            << " deg\n"

            << "Eligible           : "
            << yesNo(visibility.isEligible())
            << '\n';
    }
}

// ====================================
// 10. Main
// ====================================

int main(
    int argc,
    char* argv[]
)
{
    std::cout
        << std::fixed
        << std::setprecision(10);

    if (argc < 2)
    {
        printUsage();
        return 1;
    }

    const std::string command = argv[1];

    try
    {
        if (
            command == "--help" ||
            command == "-h" ||
            command == "help"
        )
        {
            printUsage();
            return 0;
        }

        std::cout
            << "====================================\n"
            << "ORBIT-Lab Telescope FOV Engine\n"
            << "====================================\n\n";

        if (command == "circular")
        {
            runCircular(argc, argv);
        }
        else if (command == "rectangular")
        {
            runRectangular(argc, argv);
        }
        else if (command == "track")
        {
            runTrack(argc, argv);
        }
        else
        {
            throw std::invalid_argument(
                "Unknown command: " + command
            );
        }

        std::cout
            << "\nAnalysis completed successfully.\n";

        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr
            << "\n[ERROR] "
            << exception.what()
            << '\n';

        return 1;
    }
}