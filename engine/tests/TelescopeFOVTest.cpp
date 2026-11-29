#include "astronomy/FieldOfView.hpp"
#include "astronomy/Telescope.hpp"
#include "astronomy/TelescopePointing.hpp"
#include "astronomy/FOVGeometry.hpp"
#include "astronomy/FOVContainmentResult.hpp"
#include "astronomy/AstronomicalTarget.hpp"
#include "astronomy/TargetVisibilityAnalyzer.hpp"
#include "astronomy/CelestialCoordinateTransform.hpp"

#include "core/Vector3.hpp"
#include "core/TimeUtils.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>

using namespace orbit;

namespace
{
    constexpr double EPSILON = 1.0e-9;

    int passedTests = 0;
    int failedTests = 0;

    // ====================================
    // 1. 테스트 공통 함수
    // ====================================

    double toRadians(double degrees)
    {
        return degrees *
            std::numbers::pi_v<double> / 180.0;
    }

    double toDegrees(double radians)
    {
        return radians *
            180.0 / std::numbers::pi_v<double>;
    }

    void require(
        bool condition,
        const std::string& message
    )
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    void requireNear(
        double actual,
        double expected,
        double tolerance,
        const std::string& message
    )
    {
        if (
            !std::isfinite(actual) ||
            std::abs(actual - expected) > tolerance
        )
        {
            throw std::runtime_error(
                message +
                " | expected=" +
                std::to_string(expected) +
                ", actual=" +
                std::to_string(actual)
            );
        }
    }

    template<typename Function>
    void requireThrows(
        Function function,
        const std::string& message
    )
    {
        bool thrown = false;

        try
        {
            function();
        }
        catch (const std::exception&)
        {
            thrown = true;
        }

        require(thrown, message);
    }

    template<typename Function>
    void runTest(
        const std::string& name,
        Function function
    )
    {
        try
        {
            function();

            ++passedTests;

            std::cout
                << "[PASS] "
                << name
                << '\n';
        }
        catch (const std::exception& exception)
        {
            ++failedTests;

            std::cout
                << "[FAIL] "
                << name
                << '\n'
                << "       "
                << exception.what()
                << '\n';
        }
    }

    // 적경 0도, 적위 0도를 중심으로 하는
    // 기준 망원경 방향
    TelescopePointing defaultPointing(
        double positionAngleDeg = 0.0
    )
    {
        return TelescopePointing(
            EquatorialCoordinates{
                0.0,
                0.0,
                true
            },
            positionAngleDeg
        );
    }

    // 기준 방향에 대한 접평면 각도 편차를
    // 3차원 방향 벡터로 변환한다.
    Vector3 directionFromOffsets(
        double eastDeg,
        double northDeg
    )
    {
        return Vector3(
            1.0,
            std::tan(toRadians(eastDeg)),
            std::tan(toRadians(northDeg))
        );
    }

    // ====================================
    // 2. FieldOfView 테스트
    // ====================================

    void testCircularFOV()
    {
        const auto fov =
            FieldOfView::circular(2.0);

        require(
            fov.isCircular(),
            "Expected circular FOV."
        );

        require(
            !fov.isRectangular(),
            "Circular FOV cannot be rectangular."
        );

        requireNear(
            fov.getDiameterDeg(),
            2.0,
            EPSILON,
            "Invalid diameter."
        );

        requireNear(
            fov.getRadiusDeg(),
            1.0,
            EPSILON,
            "Invalid radius."
        );

        requireNear(
            fov.getWidthDeg(),
            2.0,
            EPSILON,
            "Invalid width."
        );

        requireNear(
            fov.getHeightDeg(),
            2.0,
            EPSILON,
            "Invalid height."
        );
    }

    void testRectangularFOV()
    {
        const auto fov =
            FieldOfView::rectangular(
                4.0,
                2.0
            );

        require(
            fov.isRectangular(),
            "Expected rectangular FOV."
        );

        requireNear(
            fov.getHalfWidthDeg(),
            2.0,
            EPSILON,
            "Invalid half width."
        );

        requireNear(
            fov.getHalfHeightDeg(),
            1.0,
            EPSILON,
            "Invalid half height."
        );
    }

    void testInvalidFOV()
    {
        requireThrows(
            []
            {
                FieldOfView::circular(0.0);
            },
            "Zero FOV must be rejected."
        );

        requireThrows(
            []
            {
                FieldOfView::circular(-1.0);
            },
            "Negative FOV must be rejected."
        );

        requireThrows(
            []
            {
                FieldOfView::circular(180.0);
            },
            "180-degree FOV must be rejected."
        );

        requireThrows(
            []
            {
                FieldOfView::rectangular(
                    2.0,
                    0.0
                );
            },
            "Invalid rectangle must be rejected."
        );

        requireThrows(
            []
            {
                FieldOfView::circular(
                    std::numeric_limits<double>
                        ::quiet_NaN()
                );
            },
            "NaN FOV must be rejected."
        );

        requireThrows(
            []
            {
                FieldOfView::circular(
                    std::numeric_limits<double>
                        ::infinity()
                );
            },
            "Infinite FOV must be rejected."
        );
    }

    void testInvalidCircularGetter()
    {
        const auto fov =
            FieldOfView::rectangular(
                2.0,
                1.0
            );

        requireThrows(
            [&]
            {
                fov.getRadiusDeg();
            },
            "Rectangle must not provide a radius."
        );

        requireThrows(
            [&]
            {
                fov.getDiameterDeg();
            },
            "Rectangle must not provide a diameter."
        );
    }

    // ====================================
    // 3. Telescope 테스트
    // ====================================

    void testTelescopeProperties()
    {
        Telescope telescope(
            "TEL-001",
            "Test Telescope",
            200.0,
            1000.0,
            FieldOfView::circular(2.0)
        );

        require(
            telescope.getId() == "TEL-001",
            "Incorrect telescope ID."
        );

        require(
            telescope.getName() == "Test Telescope",
            "Incorrect telescope name."
        );

        requireNear(
            telescope.getApertureMm(),
            200.0,
            EPSILON,
            "Incorrect aperture."
        );

        requireNear(
            telescope.getFocalLengthMm(),
            1000.0,
            EPSILON,
            "Incorrect focal length."
        );

        requireNear(
            telescope.getFocalRatio(),
            5.0,
            EPSILON,
            "Incorrect focal ratio."
        );

        requireNear(
            telescope.getCollectingAreaMm2(),
            std::numbers::pi_v<double> * 10000.0,
            1.0e-8,
            "Incorrect collecting area."
        );
    }

    void testTelescopeFOVUpdate()
    {
        Telescope telescope(
            "TEL-002",
            "Test Telescope",
            150.0,
            750.0,
            FieldOfView::circular(1.0)
        );

        telescope.setFieldOfView(
            FieldOfView::rectangular(
                3.0,
                2.0
            )
        );

        require(
            telescope.getFieldOfView()
                .isRectangular(),
            "FOV update failed."
        );

        requireNear(
            telescope.getFieldOfView()
                .getWidthDeg(),
            3.0,
            EPSILON,
            "Updated FOV width is incorrect."
        );
    }

    void testInvalidTelescope()
    {
        const auto fov =
            FieldOfView::circular(2.0);

        requireThrows(
            [&]
            {
                Telescope telescope(
                    "",
                    "Test",
                    200.0,
                    1000.0,
                    fov
                );
            },
            "Empty ID must be rejected."
        );

        requireThrows(
            [&]
            {
                Telescope telescope(
                    "TEL",
                    "   ",
                    200.0,
                    1000.0,
                    fov
                );
            },
            "Blank name must be rejected."
        );

        requireThrows(
            [&]
            {
                Telescope telescope(
                    "TEL",
                    "Test",
                    0.0,
                    1000.0,
                    fov
                );
            },
            "Zero aperture must be rejected."
        );

        requireThrows(
            [&]
            {
                Telescope telescope(
                    "TEL",
                    "Test",
                    200.0,
                    -1000.0,
                    fov
                );
            },
            "Negative focal length must be rejected."
        );
    }

    // ====================================
    // 4. TelescopePointing 테스트
    // ====================================

    void testPointingNormalization()
    {
        TelescopePointing pointing(
            EquatorialCoordinates{
                370.0,
                20.0,
                true
            },
            -90.0
        );

        requireNear(
            pointing.getCenterCoordinates()
                .rightAscensionDeg,
            10.0,
            EPSILON,
            "RA normalization failed."
        );

        requireNear(
            pointing.getPositionAngleDeg(),
            270.0,
            EPSILON,
            "Position angle normalization failed."
        );
    }

    void testInvalidPointing()
    {
        requireThrows(
            []
            {
                TelescopePointing pointing(
                    EquatorialCoordinates{
                        0.0,
                        91.0,
                        true
                    }
                );
            },
            "Invalid declination must be rejected."
        );

        requireThrows(
            []
            {
                TelescopePointing pointing(
                    EquatorialCoordinates{
                        0.0,
                        20.0,
                        false
                    }
                );
            },
            "Undefined RA must be rejected "
            "outside the poles."
        );

        requireThrows(
            []
            {
                TelescopePointing pointing(
                    EquatorialCoordinates{
                        0.0,
                        0.0,
                        true
                    },
                    std::numeric_limits<double>
                        ::quiet_NaN()
                );
            },
            "Invalid position angle must be rejected."
        );
    }

    void testCenterDirection()
    {
        const TelescopePointing pointing(
            EquatorialCoordinates{
                90.0,
                0.0,
                true
            }
        );

        const Vector3 direction =
            pointing.getCenterDirection();

        requireNear(
            direction.getX(),
            0.0,
            EPSILON,
            "Incorrect center X."
        );

        requireNear(
            direction.getY(),
            1.0,
            EPSILON,
            "Incorrect center Y."
        );

        requireNear(
            direction.getZ(),
            0.0,
            EPSILON,
            "Incorrect center Z."
        );
    }

    // ====================================
    // 5. Circular FOV 테스트
    // ====================================

    void testCircularInside()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::circular(2.0),
                defaultPointing(),
                directionFromOffsets(
                    0.5,
                    0.0
                )
            );

        require(
            result.isInside(),
            "Direction must be inside."
        );

        requireNear(
            result.angularSeparationDeg,
            0.5,
            EPSILON,
            "Incorrect angular separation."
        );

        requireNear(
            result.signedMarginDeg,
            0.5,
            EPSILON,
            "Incorrect signed margin."
        );
    }

    void testCircularOutside()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::circular(2.0),
                defaultPointing(),
                directionFromOffsets(
                    1.5,
                    0.0
                )
            );

        require(
            result.isOutside(),
            "Direction must be outside."
        );

        requireNear(
            result.signedMarginDeg,
            -0.5,
            EPSILON,
            "Incorrect outside margin."
        );
    }

    void testCircularBoundary()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::circular(2.0),
                defaultPointing(),
                directionFromOffsets(
                    1.0,
                    0.0
                )
            );

        require(
            result.isBoundary(),
            "Direction must be on the boundary."
        );

        require(
            result.isContained(),
            "Boundary must be contained."
        );

        requireNear(
            result.signedMarginDeg,
            0.0,
            EPSILON,
            "Boundary margin must be zero."
        );
    }

    void testCircularRotationInvariance()
    {
        const auto fov =
            FieldOfView::circular(4.0);

        const auto direction =
            directionFromOffsets(
                0.7,
                1.2
            );

        const auto first =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(0.0),
                direction
            );

        const auto second =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(73.0),
                direction
            );

        require(
            first.status == second.status,
            "Circular FOV changed after rotation."
        );

        requireNear(
            first.signedMarginDeg,
            second.signedMarginDeg,
            EPSILON,
            "Circular margin changed after rotation."
        );
    }

    // ====================================
    // 6. Rectangular FOV 테스트
    // ====================================

    void testRectangularInside()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    4.0,
                    2.0
                ),
                defaultPointing(),
                directionFromOffsets(
                    1.5,
                    0.5
                )
            );

        require(
            result.isInside(),
            "Rectangle inside test failed."
        );

        requireNear(
            result.signedMarginDeg,
            0.5,
            EPSILON,
            "Incorrect rectangular margin."
        );
    }

    void testRectangularOutside()
    {
        const auto fov =
            FieldOfView::rectangular(
                4.0,
                2.0
            );

        require(
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                directionFromOffsets(
                    2.1,
                    0.0
                )
            ).isOutside(),
            "Horizontal outside test failed."
        );

        require(
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                directionFromOffsets(
                    0.0,
                    1.1
                )
            ).isOutside(),
            "Vertical outside test failed."
        );
    }

    void testRectangularBoundary()
    {
        const auto fov =
            FieldOfView::rectangular(
                4.0,
                2.0
            );

        require(
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                directionFromOffsets(
                    2.0,
                    0.0
                )
            ).isBoundary(),
            "Horizontal boundary test failed."
        );

        require(
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                directionFromOffsets(
                    0.0,
                    -1.0
                )
            ).isBoundary(),
            "Vertical boundary test failed."
        );
    }

    void testRectangularCorner()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    4.0,
                    2.0
                ),
                defaultPointing(),
                directionFromOffsets(
                    2.0,
                    1.0
                )
            );

        require(
            result.isBoundary(),
            "Rectangle corner must be a boundary."
        );

        require(
            result.isContained(),
            "Rectangle corner must be contained."
        );
    }

    // ====================================
    // 7. Position Angle 테스트
    // ====================================

    void testRotation90Degrees()
    {
        const auto fov =
            FieldOfView::rectangular(
                4.0,
                2.0
            );

        const auto direction =
            directionFromOffsets(
                1.5,
                0.0
            );

        require(
            FOVGeometry::contains(
                fov,
                defaultPointing(0.0),
                direction
            ),
            "Expected inside at PA=0."
        );

        require(
            !FOVGeometry::contains(
                fov,
                defaultPointing(90.0),
                direction
            ),
            "Expected outside at PA=90."
        );
    }

    void testRotation45Degrees()
    {
        const double slope =
            std::tan(toRadians(1.5)) /
            std::sqrt(2.0);

        const Vector3 direction(
            1.0,
            slope,
            slope
        );

        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    2.0,
                    4.0
                ),
                defaultPointing(45.0),
                direction
            );

        require(
            result.isInside(),
            "45-degree rotation failed."
        );

        require(
            result.projectedCoordinates.has_value(),
            "Missing projected coordinates."
        );

        const auto& projected =
            result.projectedCoordinates.value();

        requireNear(
            projected.horizontalOffsetDeg,
            0.0,
            EPSILON,
            "Rotated horizontal offset failed."
        );

        requireNear(
            projected.verticalOffsetDeg,
            1.5,
            EPSILON,
            "Rotated vertical offset failed."
        );
    }

    void testRotation180And270Degrees()
    {
        const auto fov =
            FieldOfView::rectangular(
                6.0,
                6.0
            );

        const auto direction =
            directionFromOffsets(
                1.0,
                0.5
            );

        const auto first =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(180.0),
                direction
            );

        const auto second =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(270.0),
                direction
            );

        require(
            first.projectedCoordinates.has_value() &&
            second.projectedCoordinates.has_value(),
            "Missing rotated projection."
        );

        requireNear(
            first.projectedCoordinates
                ->horizontalOffsetDeg,
            -1.0,
            EPSILON,
            "PA=180 horizontal offset failed."
        );

        requireNear(
            first.projectedCoordinates
                ->verticalOffsetDeg,
            -0.5,
            EPSILON,
            "PA=180 vertical offset failed."
        );

        requireNear(
            second.projectedCoordinates
                ->horizontalOffsetDeg,
            0.5,
            EPSILON,
            "PA=270 horizontal offset failed."
        );

        requireNear(
            second.projectedCoordinates
                ->verticalOffsetDeg,
            -1.0,
            EPSILON,
            "PA=270 vertical offset failed."
        );
    }

    // ====================================
    // 8. Gnomonic Projection 테스트
    // ====================================

    void testGnomonicProjection()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    10.0,
                    10.0
                ),
                defaultPointing(),
                directionFromOffsets(
                    2.0,
                    -3.0
                )
            );

        require(
            result.projectedCoordinates.has_value(),
            "Projection must exist."
        );

        const auto& projection =
            result.projectedCoordinates.value();

        requireNear(
            projection.x,
            std::tan(toRadians(2.0)),
            EPSILON,
            "Incorrect projected X."
        );

        requireNear(
            projection.y,
            std::tan(toRadians(-3.0)),
            EPSILON,
            "Incorrect projected Y."
        );

        requireNear(
            projection.horizontalOffsetDeg,
            2.0,
            EPSILON,
            "Incorrect horizontal offset."
        );

        requireNear(
            projection.verticalOffsetDeg,
            -3.0,
            EPSILON,
            "Incorrect vertical offset."
        );
    }

    // ====================================
    // 9. 특이 좌표 및 후방 방향 테스트
    // ====================================

    void testRightAscensionWrapAround()
    {
        const TelescopePointing pointing(
            EquatorialCoordinates{
                359.9,
                0.0,
                true
            }
        );

        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::circular(1.0),
                pointing,
                EquatorialCoordinates{
                    0.1,
                    0.0,
                    true
                }
            );

        require(
            result.isInside(),
            "RA wrap-around failed."
        );

        requireNear(
            result.angularSeparationDeg,
            0.2,
            EPSILON,
            "Incorrect RA wrap separation."
        );
    }

    void testNorthCelestialPole()
    {
        const TelescopePointing pointing(
            EquatorialCoordinates{
                125.0,
                90.0,
                true
            }
        );

        require(
            !pointing.getCenterCoordinates()
                .rightAscensionDefined,
            "Pole RA must be undefined."
        );

        requireNear(
            pointing.getCenterCoordinates()
                .rightAscensionDeg,
            0.0,
            EPSILON,
            "Pole reference RA must be zero."
        );

        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    4.0,
                    4.0
                ),
                pointing,
                EquatorialCoordinates{
                    90.0,
                    89.0,
                    true
                }
            );

        require(
            result.isInside(),
            "North pole FOV failed."
        );

        requireNear(
            result.angularSeparationDeg,
            1.0,
            EPSILON,
            "Incorrect north pole separation."
        );
    }

    void testSouthCelestialPole()
    {
        const TelescopePointing pointing(
            EquatorialCoordinates{
                250.0,
                -90.0,
                true
            }
        );

        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    4.0,
                    4.0
                ),
                pointing,
                EquatorialCoordinates{
                    180.0,
                    -89.0,
                    true
                }
            );

        require(
            result.isInside(),
            "South pole FOV failed."
        );

        requireNear(
            result.angularSeparationDeg,
            1.0,
            EPSILON,
            "Incorrect south pole separation."
        );
    }

    void testZenithPointing()
    {
        constexpr double latitudeDeg = 36.0;
        constexpr double localSiderealDeg = 120.0;

        const TelescopePointing pointing(
            EquatorialCoordinates{
                localSiderealDeg,
                latitudeDeg,
                true
            }
        );

        const auto horizontal =
            pointing.getHorizontalCenterAtLST(
                latitudeDeg,
                localSiderealDeg
            );

        requireNear(
            horizontal.altitudeDeg,
            90.0,
            1.0e-7,
            "Incorrect zenith altitude."
        );

        require(
            FOVGeometry::contains(
                FieldOfView::rectangular(
                    2.0,
                    2.0
                ),
                pointing,
                pointing.getCenterDirection()
            ),
            "Zenith center must be contained."
        );
    }

    void testRearHemisphere()
    {
        const Vector3 direction(
            -1.0,
             0.0,
             0.0
        );

        const auto circular =
            FOVGeometry::evaluate(
                FieldOfView::circular(20.0),
                defaultPointing(),
                direction
            );

        const auto rectangular =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    20.0,
                    20.0
                ),
                defaultPointing(),
                direction
            );

        require(
            circular.isOutside() &&
            rectangular.isOutside(),
            "Rear direction must be outside."
        );

        require(
            !circular.inFront &&
            !rectangular.inFront,
            "Rear direction cannot be in front."
        );

        require(
            !circular.projectedCoordinates.has_value() &&
            !rectangular.projectedCoordinates.has_value(),
            "Rear direction must not be projected."
        );

        requireNear(
            circular.angularSeparationDeg,
            180.0,
            EPSILON,
            "Incorrect antipodal separation."
        );
    }

    void testHemisphereBoundary()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::rectangular(
                    10.0,
                    10.0
                ),
                defaultPointing(),
                Vector3(
                    0.0,
                    1.0,
                    0.0
                )
            );

        require(
            result.isOutside(),
            "Perpendicular direction must be outside."
        );

        require(
            !result.inFront,
            "Perpendicular direction is not in front."
        );

        require(
            !result.projectedCoordinates.has_value(),
            "Projection must be undefined."
        );
    }

    // ====================================
    // 10. 수치 안정성 및 예외 테스트
    // ====================================

    void testNarrowFOV()
    {
        const auto fov =
            FieldOfView::circular(1.0e-6);

        const auto inside =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                directionFromOffsets(
                    2.0e-7,
                    0.0
                )
            );

        const auto outside =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                directionFromOffsets(
                    8.0e-7,
                    0.0
                )
            );

        require(
            inside.isInside(),
            "Narrow FOV inside test failed."
        );

        require(
            outside.isOutside(),
            "Narrow FOV outside test failed."
        );

        const auto rectangle =
            FieldOfView::rectangular(
                1.0e-6,
                2.0e-6
            );

        require(
            FOVGeometry::contains(
                rectangle,
                defaultPointing(),
                directionFromOffsets(
                    2.0e-7,
                    5.0e-7
                )
            ),
            "Narrow rectangular FOV failed."
        );
    }

    void testToleranceLimit()
    {
        const auto result =
            FOVGeometry::evaluate(
                FieldOfView::circular(2.0),
                defaultPointing(),
                Vector3(
                    1.0,
                    0.0,
                    0.0
                ),
                100.0
            );

        requireNear(
            result.effectiveToleranceDeg,
            0.01,
            EPSILON,
            "Tolerance limit failed."
        );

        require(
            result.isInside(),
            "Center must remain inside."
        );
    }

    void testVectorScaleInvariance()
    {
        const auto fov =
            FieldOfView::circular(5.0);

        const auto direction =
            directionFromOffsets(
                1.0,
                0.5
            );

        const auto normal =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                direction
            );

        const auto large =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                direction * 1.0e200
            );

        const auto small =
            FOVGeometry::evaluate(
                fov,
                defaultPointing(),
                direction * 1.0e-200
            );

        require(
            normal.status == large.status &&
            normal.status == small.status,
            "Vector scale changed containment."
        );

        requireNear(
            large.angularSeparationDeg,
            normal.angularSeparationDeg,
            EPSILON,
            "Large vector normalization failed."
        );

        requireNear(
            small.angularSeparationDeg,
            normal.angularSeparationDeg,
            EPSILON,
            "Small vector normalization failed."
        );
    }

    void testInvalidDirection()
    {
        const auto fov =
            FieldOfView::circular(2.0);

        requireThrows(
            [&]
            {
                FOVGeometry::evaluate(
                    fov,
                    defaultPointing(),
                    Vector3(0.0, 0.0, 0.0)
                );
            },
            "Zero vector must be rejected."
        );

        requireThrows(
            [&]
            {
                FOVGeometry::evaluate(
                    fov,
                    defaultPointing(),
                    Vector3(
                        std::numeric_limits<double>
                            ::infinity(),
                        0.0,
                        0.0
                    )
                );
            },
            "Infinite direction must be rejected."
        );

        requireThrows(
            [&]
            {
                FOVGeometry::evaluate(
                    fov,
                    defaultPointing(),
                    Vector3(
                        1.0,
                        std::numeric_limits<double>
                            ::quiet_NaN(),
                        0.0
                    )
                );
            },
            "NaN direction must be rejected."
        );
    }

    void testInvalidTolerance()
    {
        const auto fov =
            FieldOfView::circular(2.0);

        const Vector3 direction(
            1.0,
            0.0,
            0.0
        );

        requireThrows(
            [&]
            {
                FOVGeometry::evaluate(
                    fov,
                    defaultPointing(),
                    direction,
                    -1.0
                );
            },
            "Negative tolerance must be rejected."
        );

        requireThrows(
            [&]
            {
                FOVGeometry::evaluate(
                    fov,
                    defaultPointing(),
                    direction,
                    std::numeric_limits<double>
                        ::quiet_NaN()
                );
            },
            "NaN tolerance must be rejected."
        );

        requireThrows(
            [&]
            {
                FOVGeometry::evaluate(
                    fov,
                    defaultPointing(),
                    direction,
                    std::numeric_limits<double>
                        ::infinity()
                );
            },
            "Infinite tolerance must be rejected."
        );
    }

    // ====================================
    // 11. 기존 천체 분석 엔진 연동 테스트
    // ====================================

    void testTargetTracking()
    {
        const AstronomicalTarget target(
            "M31",
            "Andromeda Galaxy",
            TargetType::Galaxy,
            TargetReferenceFrame::ICRS,
            EquatorialCoordinates{
                10.6847,
                41.2690,
                true
            }
        );

        const auto time =
            TimeUtils::parseISO8601(
                "2026-11-26T12:00:00Z"
            );

        constexpr double latitudeDeg = 36.8151;
        constexpr double longitudeDeg = 127.1139;

        const TargetVisibilityAnalyzer analyzer;

        const auto visibility =
            analyzer.analyze(
                target,
                latitudeDeg,
                longitudeDeg,
                time
            );

        const auto pointing =
            TelescopePointing::trackTarget(
                target,
                latitudeDeg,
                longitudeDeg,
                time,
                analyzer,
                30.0
            );

        const auto horizontal =
            pointing.getHorizontalCenter(
                latitudeDeg,
                longitudeDeg,
                time
            );

        requireNear(
            horizontal.altitudeDeg,
            visibility.horizontal.altitudeDeg,
            EPSILON,
            "Tracked altitude mismatch."
        );

        requireNear(
            CelestialCoordinateTransform::
                angularSeparationDeg(
                    horizontal,
                    visibility.horizontal
                ),
            0.0,
            EPSILON,
            "Tracked horizontal direction mismatch."
        );

        requireNear(
            CelestialCoordinateTransform::
                angularSeparationDeg(
                    pointing.getCenterCoordinates(),
                    visibility.meanOfDateCoordinates
                ),
            0.0,
            EPSILON,
            "Tracked equatorial direction mismatch."
        );

        requireNear(
            pointing.getPositionAngleDeg(),
            30.0,
            EPSILON,
            "Tracking position angle mismatch."
        );

        require(
            FOVGeometry::contains(
                FieldOfView::circular(1.0),
                pointing,
                visibility.meanOfDateCoordinates
            ),
            "Tracked target must be contained."
        );
    }

    // ====================================
    // 12. 무작위 기하학 검증
    // ====================================

    void testRandomizedGeometry()
    {
        constexpr int SAMPLE_COUNT = 10000;

        // 고정 Seed를 사용하여 재현성을 확보한다.
        std::mt19937_64 generator(20261129);

        std::uniform_real_distribution<double>
            raDistribution(0.0, 360.0);

        std::uniform_real_distribution<double>
            decDistribution(-89.0, 89.0);

        std::uniform_real_distribution<double>
            paDistribution(0.0, 360.0);

        std::uniform_real_distribution<double>
            fovDistribution(0.1, 20.0);

        std::uniform_real_distribution<double>
            offsetDistribution(-2.0, 2.0);

        double maxProjectionError = 0.0;
        double maxAngularError = 0.0;

        for (int i = 0; i < SAMPLE_COUNT; ++i)
        {
            const double raDeg =
                raDistribution(generator);

            const double decDeg =
                decDistribution(generator);

            const double paDeg =
                paDistribution(generator);

            const double widthDeg =
                fovDistribution(generator);

            const double heightDeg =
                fovDistribution(generator);

            const double radiusDeg =
                widthDeg / 2.0;

            const double ra =
                toRadians(raDeg);

            const double dec =
                toRadians(decDeg);

            const double pa =
                toRadians(paDeg);

            // FOVGeometry 내부의 기저 생성 함수를
            // 직접 사용하지 않고 분석적 공식으로 구성한다.
            const Vector3 center(
                std::cos(dec) * std::cos(ra),
                std::cos(dec) * std::sin(ra),
                std::sin(dec)
            );

            const Vector3 east(
                -std::sin(ra),
                 std::cos(ra),
                 0.0
            );

            const Vector3 north(
                -std::sin(dec) * std::cos(ra),
                -std::sin(dec) * std::sin(ra),
                 std::cos(dec)
            );

            const Vector3 xAxis =
                east * std::cos(pa) -
                north * std::sin(pa);

            const Vector3 yAxis =
                east * std::sin(pa) +
                north * std::cos(pa);

            const double xLimit =
                std::tan(
                    toRadians(widthDeg / 2.0)
                );

            const double yLimit =
                std::tan(
                    toRadians(heightDeg / 2.0)
                );

            // 접평면에서 무작위 좌표를 먼저 생성한다.
            const double expectedX =
                offsetDistribution(generator) *
                xLimit;

            const double expectedY =
                offsetDistribution(generator) *
                yLimit;

            // 역투영: 접평면 좌표로부터
            // 3차원 방향 벡터를 구성한다.
            const Vector3 direction =
                center +
                xAxis * expectedX +
                yAxis * expectedY;

            const TelescopePointing pointing(
                EquatorialCoordinates{
                    raDeg,
                    decDeg,
                    true
                },
                paDeg
            );

            const auto rectangular =
                FOVGeometry::evaluate(
                    FieldOfView::rectangular(
                        widthDeg,
                        heightDeg
                    ),
                    pointing,
                    direction
                );

            const auto circular =
                FOVGeometry::evaluate(
                    FieldOfView::circular(
                        widthDeg
                    ),
                    pointing,
                    direction
                );

            // 접평면의 직접 비교를 기준값으로 사용한다.
            const bool expectedRectangle =
                std::abs(expectedX) <= xLimit &&
                std::abs(expectedY) <= yLimit;

            const double expectedAngle =
                toDegrees(
                    std::atan(
                        std::hypot(
                            expectedX,
                            expectedY
                        )
                    )
                );

            const bool expectedCircle =
                expectedAngle <= radiusDeg;

            // 경계 허용 오차 안에서는
            // 엄밀한 수학적 판정과 실제 구현 판정이
            // 다를 수 있으므로 별도로 처리한다.
            const double expectedRectangleMargin =
                std::min(
                    widthDeg / 2.0 -
                        toDegrees(
                            std::atan(
                                std::abs(expectedX)
                            )
                        ),
                    heightDeg / 2.0 -
                        toDegrees(
                            std::atan(
                                std::abs(expectedY)
                            )
                        )
                );

            const double expectedCircleMargin =
                radiusDeg - expectedAngle;

            if (
                std::abs(expectedRectangleMargin) >
                rectangular.effectiveToleranceDeg
            )
            {
                require(
                    rectangular.isContained() ==
                        expectedRectangle,
                    "Random rectangle mismatch "
                    "at sample " +
                    std::to_string(i)
                );
            }

            if (
                std::abs(expectedCircleMargin) >
                circular.effectiveToleranceDeg
            )
            {
                require(
                    circular.isContained() ==
                        expectedCircle,
                    "Random circle mismatch "
                    "at sample " +
                    std::to_string(i)
                );
            }

            require(
                rectangular.projectedCoordinates
                    .has_value(),
                "Random projection missing."
            );

            const auto& projected =
                rectangular.projectedCoordinates
                    .value();

            const double projectionError =
                std::max(
                    std::abs(
                        projected.x - expectedX
                    ),
                    std::abs(
                        projected.y - expectedY
                    )
                );

            const double angularError =
                std::abs(
                    circular.angularSeparationDeg -
                    expectedAngle
                );

            maxProjectionError =
                std::max(
                    maxProjectionError,
                    projectionError
                );

            maxAngularError =
                std::max(
                    maxAngularError,
                    angularError
                );

            require(
                projectionError <= 1.0e-10,
                "Random projection error too large."
            );

            require(
                angularError <= 1.0e-9,
                "Random angular error too large."
            );
        }

        std::cout
            << std::scientific
            << std::setprecision(10)
            << "       Random samples: "
            << SAMPLE_COUNT
            << '\n'
            << "       Max projection error: "
            << maxProjectionError
            << '\n'
            << "       Max angular error: "
            << maxAngularError
            << " deg\n"
            << std::defaultfloat;
    }
}

// ====================================
// 13. Main
// ====================================

int main()
{
    std::cout
        << "====================================\n"
        << "ORBIT-Lab Telescope FOV Verification\n"
        << "====================================\n\n";

    runTest("Circular FOV properties",
            testCircularFOV);

    runTest("Rectangular FOV properties",
            testRectangularFOV);

    runTest("Invalid FOV rejection",
            testInvalidFOV);

    runTest("Invalid circular getter",
            testInvalidCircularGetter);

    runTest("Telescope properties",
            testTelescopeProperties);

    runTest("Telescope FOV update",
            testTelescopeFOVUpdate);

    runTest("Invalid telescope rejection",
            testInvalidTelescope);

    runTest("Pointing normalization",
            testPointingNormalization);

    runTest("Invalid pointing rejection",
            testInvalidPointing);

    runTest("Center direction",
            testCenterDirection);

    runTest("Circular inside",
            testCircularInside);

    runTest("Circular outside",
            testCircularOutside);

    runTest("Circular boundary",
            testCircularBoundary);

    runTest("Circular rotation invariance",
            testCircularRotationInvariance);

    runTest("Rectangular inside",
            testRectangularInside);

    runTest("Rectangular outside",
            testRectangularOutside);

    runTest("Rectangular boundary",
            testRectangularBoundary);

    runTest("Rectangular corner",
            testRectangularCorner);

    runTest("Position angle 90 degrees",
            testRotation90Degrees);

    runTest("Position angle 45 degrees",
            testRotation45Degrees);

    runTest("Position angles 180 and 270 degrees",
            testRotation180And270Degrees);

    runTest("Gnomonic projection",
            testGnomonicProjection);

    runTest("Right ascension wrap-around",
            testRightAscensionWrapAround);

    runTest("North celestial pole",
            testNorthCelestialPole);

    runTest("South celestial pole",
            testSouthCelestialPole);

    runTest("Zenith pointing",
            testZenithPointing);

    runTest("Rear hemisphere rejection",
            testRearHemisphere);

    runTest("Hemisphere boundary",
            testHemisphereBoundary);

    runTest("Narrow FOV",
            testNarrowFOV);

    runTest("Boundary tolerance limit",
            testToleranceLimit);

    runTest("Vector scale invariance",
            testVectorScaleInvariance);

    runTest("Invalid direction rejection",
            testInvalidDirection);

    runTest("Invalid tolerance rejection",
            testInvalidTolerance);

    runTest("Astronomical target tracking",
            testTargetTracking);

    runTest("Randomized geometry verification",
            testRandomizedGeometry);

    const int totalTests =
        passedTests + failedTests;

    std::cout
        << "\n====================================\n"
        << "Total tests : " << totalTests << '\n'
        << "Passed      : " << passedTests << '\n'
        << "Failed      : " << failedTests << '\n'
        << "Result      : "
        << (failedTests == 0 ? "PASS" : "FAIL")
        << "\n====================================\n";

    return failedTests == 0 ? 0 : 1;
}