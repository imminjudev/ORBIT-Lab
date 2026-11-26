
#include <iostream>
#include <iomanip>
#include <exception>

#include "core/TimeUtils.hpp"
#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "coordinates/CoordinateTransform.hpp"
#include "observation/Observer.hpp"

using namespace orbit;

void printObservation(
    const TopocentricCoordinate& observation
)
{
    std::cout << "Azimuth: ";

    if (observation.azimuthDefined)
    {
        std::cout << observation.azimuth
                  << " deg\n";
    }
    else
    {
        std::cout << "Undefined\n";
    }

    std::cout << "Elevation: "
              << observation.elevation
              << " deg\n";

    std::cout << "Range: "
              << observation.range
              << " km\n";

    std::cout << "Above Horizon: "
              << std::boolalpha
              << observation.isAboveHorizon()
              << "\n\n";
}

int main()
{
    std::cout << "====================================\n";
    std::cout << "          ORBIT Lab v0.1.0          \n";
    std::cout << "  Satellite Orbit Simulation Engine \n";
    std::cout << "====================================\n\n";

    try
    {
        std::cout << std::fixed
                  << std::setprecision(8);

        // ISS 데이터 읽기
        const auto records =
            OMMParser::loadFromFile(
                "data/samples/iss.csv"
            );

        const auto& iss = records.at(0);

        SGP4Propagator propagator;
        propagator.initialize(iss);

        // 관측자 설정
        Observer observer(
            "Cheonan",
            GeodeticCoordinate{
                36.8151,
                127.1139,
                0.05
            }
        );

        const auto location =
            observer.getLocation();

        std::cout << "[OBSERVER]\n";

        std::cout << "Name: "
                  << observer.getName() << "\n";

        std::cout << "Latitude: "
                  << location.latitude << " deg\n";

        std::cout << "Longitude: "
                  << location.longitude << " deg\n";

        std::cout << "Altitude: "
                  << location.altitude << " km\n\n";

        // 재현 가능한 테스트를 위해 Epoch 사용
        const auto time =
            propagator.getEpoch();

        const auto teme =
            propagator.propagate(time);

        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

        const auto observation =
            CoordinateTransform::ecefToTopocentric(
                ecef.position,
                observer.getLocation()
            );

        std::cout << "[SATELLITE]\n";

        std::cout << "Name: "
                  << iss.name << "\n";

        std::cout << "UTC: "
                  << TimeUtils::toISO8601(time)
                  << "\n\n";

        std::cout << "[ISS OBSERVATION]\n";

        printObservation(observation);

        // ENU 검증
        std::cout << "[EAST TEST]\n";

        printObservation(
            CoordinateTransform::enuToTopocentric(
                Vector3(100.0, 0.0, 0.0)
            )
        );

        std::cout << "[NORTH TEST]\n";

        printObservation(
            CoordinateTransform::enuToTopocentric(
                Vector3(0.0, 100.0, 0.0)
            )
        );

        std::cout << "[ZENITH TEST]\n";

        printObservation(
            CoordinateTransform::enuToTopocentric(
                Vector3(0.0, 0.0, 400.0)
            )
        );

        std::cout << "[45 DEGREE TEST]\n";

        printObservation(
            CoordinateTransform::enuToTopocentric(
                Vector3(100.0, 0.0, 100.0)
            )
        );

        std::cout << "[BELOW HORIZON TEST]\n";

        printObservation(
            CoordinateTransform::enuToTopocentric(
                Vector3(0.0, 100.0, -100.0)
            )
        );

        // 관측자 ECEF 위치 바로 위에 위성 생성
        const auto overheadPosition =
            CoordinateTransform::geodeticToECEF(
                GeodeticCoordinate{
                    location.latitude,
                    location.longitude,
                    location.altitude + 400.0
                }
            );

        std::cout << "[ECEF OVERHEAD TEST]\n";

        printObservation(
            CoordinateTransform::ecefToTopocentric(
                overheadPosition,
                observer.getLocation()
            )
        );
    }
    catch (const std::exception& error)
    {
        std::cerr << "[ERROR] "
                  << error.what() << "\n";

        return 1;
    }

    return 0;
}
