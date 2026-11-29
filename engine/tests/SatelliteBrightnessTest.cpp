#include "astronomy/SatellitePhotometricProperties.hpp"
#include "astronomy/SolarPhaseCalculator.hpp"
#include "astronomy/AtmosphericExtinctionCalculator.hpp"
#include "astronomy/SatelliteBrightnessCalculator.hpp"
#include "astronomy/BrightnessInterferenceAnalyzer.hpp"
#include "astronomy/ExposureInterferenceAnalyzer.hpp"
#include "astronomy/InterferenceIntervalMerger.hpp"
#include "astronomy/FOVCrossingAnalyzer.hpp"
#include "astronomy/TargetCatalogParser.hpp"
#include "astronomy/EclipseCalculator.hpp"

#include "satellite/OMMParser.hpp"
#include "propagation/SGP4Propagator.hpp"
#include "observation/Observer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orbit;

namespace
{
    using TimePoint = TimeUtils::TimePoint;
    using Properties = SatellitePhotometricProperties;
    using Phase = SolarPhaseCalculator;
    using Atmosphere = AtmosphericExtinctionCalculator;
    using Calculator = SatelliteBrightnessCalculator;
    using Analyzer = BrightnessInterferenceAnalyzer;
    using Status = SatelliteBrightnessStatus;

    constexpr double AU =
        SatelliteBrightnessConfig::AU_KM;

    constexpr double PI =
        std::numbers::pi_v<double>;

    int passedTests = 0;
    int failedTests = 0;

    const TimePoint BASE_TIME =
        TimeUtils::parseISO8601("2026-11-26T12:00:00Z");

    // 1. 공통 검증 함수
    void require(bool condition, const std::string& message)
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
        if (!std::isfinite(actual) ||
            std::abs(actual - expected) > tolerance)
        {
            throw std::runtime_error(
                message +
                " | expected=" + std::to_string(expected) +
                ", actual=" + std::to_string(actual)
            );
        }
    }

    template<typename Exception, typename Function>
    void requireThrows(
        Function function,
        const std::string& message
    )
    {
        try
        {
            function();
        }
        catch (const Exception&)
        {
            return;
        }

        throw std::runtime_error(message);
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

            std::cout << "[PASS] " << name << '\n';
        }
        catch (const std::exception& exception)
        {
            ++failedTests;

            std::cout
                << "[FAIL] " << name << '\n'
                << "       " << exception.what() << '\n';
        }
    }

    TimePoint timeAt(double seconds)
    {
        return BASE_TIME +
            std::chrono::duration_cast<TimePoint::duration>(
                std::chrono::duration<double>(seconds)
            );
    }

    double secondsAt(const TimePoint& time)
    {
        return std::chrono::duration<double>(
            time - BASE_TIME
        ).count();
    }

    // 2. 합성 기하학적 중첩 결과 생성
    InterferenceInterval makeInterval(
        int noradId,
        double start,
        double end,
        const std::string& exposureId = "EXP-1"
    )
    {
        InterferenceInterval interval;

        interval.exposureId = exposureId;
        interval.targetId = "M31";
        interval.noradId = noradId;

        interval.satelliteName =
            "SAT-" + std::to_string(noradId);

        interval.span = {
            timeAt(start),
            timeAt(end)
        };

        interval.sourceEntryTime = timeAt(start);
        interval.sourceExitTime = timeAt(end);

        interval.sourceMinimumAngularSeparationDeg = 0.1;

        interval.sourceEntryRefined = true;
        interval.sourceExitRefined = true;

        interval.sourceEntryBoundaryWidthSeconds = 0.005;
        interval.sourceExitBoundaryWidthSeconds = 0.005;

        interval.usedApproximateFrameTransform = false;

        return interval;
    }

    ExposureInterferenceResult makeGeometricResult(
        double start,
        double end,
        const std::vector<InterferenceInterval>& intervals,
        const std::string& exposureId = "EXP-1"
    )
    {
        const ExposureInterval exposure(
            exposureId,
            "M31",
            timeAt(start),
            timeAt(end)
        );

        ExposureInterferenceResult result(exposure);

        result.interferenceIntervals = intervals;

        result.mergedIntervals =
            InterferenceIntervalMerger::merge(intervals);

        std::vector<int> ids;

        for (const auto& interval : intervals)
        {
            ids.push_back(interval.noradId);
        }

        std::sort(ids.begin(), ids.end());

        ids.erase(
            std::unique(ids.begin(), ids.end()),
            ids.end()
        );

        if (ids.empty())
        {
            ids.push_back(10001);
        }

        for (std::size_t i = 0; i < ids.size(); ++i)
        {
            ExposureAnalysisCoverage coverage;

            coverage.noradId = ids[i];
            coverage.satelliteName =
                "SAT-" + std::to_string(ids[i]);

            coverage.sourceAnalysisIndex = i;

            coverage.analyzedOverlap =
                InterferenceTimeSpan{
                    timeAt(start),
                    timeAt(end)
                };

            coverage.maximumSampleGapSeconds = 1.0;

            coverage.usedApproximateFrameTransform = false;

            result.coverage.push_back(coverage);
        }

        return result;
    }

    // 3. 합성 밝기 평가 결과 생성
    SatelliteBrightnessResult makeBrightnessSample(
        const Properties& property,
        const TimePoint& time,
        const SatelliteBrightnessConfig& config,
        double magnitude,
        double illumination = 1.0
    )
    {
        SatelliteBrightnessResult result;

        result.noradId = property.getNoradId();
        result.timestamp = time;
        result.config = config;

        result.propertySource = property.getSource();
        result.projectedAreaM2 = property.getProjectedAreaM2();
        result.diffuseReflectance = property.getDiffuseReflectance();
        result.geometricAlbedo = property.getGeometricAlbedo();

        result.satelliteDirection.noradId =
            property.getNoradId();

        result.satelliteDirection.timestamp = time;
        result.satelliteDirection.rangeKm = 500.0;

        result.satelliteDirection.horizontal.altitudeDeg = 45.0;

        result.satelliteDirection
            .usedApproximateFrameTransform = false;

        result.solarPosition.timestamp = time;
        result.solarObservation.elevation = -20.0;

        result.observerDistanceKm = 500.0;
        result.sunDistanceKm = AU;
        result.sunDistanceAU = 1.0;

        result.phaseAngleDeg = 0.0;
        result.phaseFunction = 1.0;
        result.phaseMagnitudeLoss = 0.0;

        result.eclipse.timestamp = time;

        result.eclipse.illuminationFraction = illumination;

        result.eclipse.type =
            illumination == 0.0
                ? EclipseType::Umbra
                : illumination == 1.0
                    ? EclipseType::Sunlit
                    : EclipseType::Penumbra;

        result.illuminationMagnitudeLoss =
            illumination > 0.0
                ? -2.5 * std::log10(illumination)
                : std::numeric_limits<double>::infinity();

        result.aboveHorizon = true;

        result.meetsMinimumAltitude =
            45.0 >= config.minimumSatelliteAltitudeDeg;

        result.darkEnough =
            -20.0 <= config.maximumSolarAltitudeDeg;

        result.usedApproximateFrameTransform = false;
        result.usedLambertianApproximation = true;

        if (illumination == 0.0 || !property.isReflective())
        {
            result.apparentMagnitude =
                std::numeric_limits<double>::infinity();

            result.relativeFlux = 0.0;
            result.status = Status::NoReflectedSunlight;

            return result;
        }

        result.apparentMagnitude = magnitude;

        result.relativeFlux =
            Calculator::magnitudeToFlux(
                magnitude,
                config.solarApparentMagnitude
            );

        result.meetsMagnitudeThreshold =
            magnitude <= config.limitingMagnitude;

        if (!result.meetsMinimumAltitude)
        {
            result.status = Status::BelowMinimumAltitude;
        }
        else if (config.requireDarkSky && !result.darkEnough)
        {
            result.status = Status::SkyTooBright;
        }
        else
        {
            result.status =
                result.meetsMagnitudeThreshold
                    ? Status::BrightEnough
                    : Status::FainterThanThreshold;
        }

        return result;
    }

    Analyzer::PhotometricCatalog makeCatalog()
    {
        return {
            {
                10001,
                Properties(10001, 10.0, 0.3)
            },
            {
                10002,
                Properties(10002, 20.0, 0.4)
            }
        };
    }

    // ====================================
    // 4. Photometric Properties
    // ====================================

    void testPhotometricProperties()
    {
        const Properties property(
            25544,
            PI * 4.0,
            0.3
        );

        require(property.getNoradId() == 25544,
            "Incorrect NORAD ID.");

        requireNear(
            property.getGeometricAlbedo(),
            0.2, 1.0e-12,
            "Incorrect geometric albedo."
        );

        requireNear(
            property.getEquivalentRadiusM(),
            2.0, 1.0e-12,
            "Incorrect equivalent radius."
        );

        requireNear(
            property.getEquivalentDiameterM(),
            4.0, 1.0e-12,
            "Incorrect equivalent diameter."
        );

        require(property.isAssumed(),
            "Incorrect default property source.");

        require(property.isReflective(),
            "Reflective property was not recognized.");
    }

    void testPropertySource()
    {
        const Properties estimated(
            10001, 10.0, 0.3,
            PhotometricPropertySource::Estimated
        );

        const Properties measured(
            10002, 10.0, 0.3,
            PhotometricPropertySource::Measured
        );

        require(estimated.isEstimated(),
            "Estimated source failed.");

        require(measured.isMeasured(),
            "Measured source failed.");
    }

    void testNonReflectiveProperty()
    {
        const Properties property(10001, 10.0, 0.0);

        require(!property.isReflective(),
            "Zero reflectance must not reflect sunlight.");

        requireNear(
            property.getGeometricAlbedo(),
            0.0, 1.0e-12,
            "Incorrect zero albedo."
        );
    }

    void testInvalidProperties()
    {
        requireThrows<std::invalid_argument>(
            [] { Properties(0, 10.0, 0.3); },
            "Invalid NORAD ID accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Properties(10001, 0.0, 0.3); },
            "Zero projected area accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Properties(10001, 10.0, -0.1); },
            "Negative reflectance accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Properties(10001, 10.0, 1.1); },
            "Reflectance greater than one accepted."
        );

        requireThrows<std::invalid_argument>(
            []
            {
                Properties(
                    10001,
                    std::numeric_limits<double>::infinity(),
                    0.3
                );
            },
            "Infinite projected area accepted."
        );
    }

    // ====================================
    // 5. Solar Phase Function
    // ====================================

    void testPhaseGeometry()
    {
        const Vector3 satellite(0.0, 0.0, 0.0);
        const Vector3 sun(1.0, 0.0, 0.0);

        requireNear(
            Phase::calculatePhaseAngleDeg(
                satellite, sun,
                Vector3(2.0, 0.0, 0.0)
            ),
            0.0, 1.0e-12, "Zero phase failed."
        );

        requireNear(
            Phase::calculatePhaseAngleDeg(
                satellite, sun,
                Vector3(0.0, 1.0, 0.0)
            ),
            90.0, 1.0e-12, "Quadrature phase failed."
        );

        requireNear(
            Phase::calculatePhaseAngleDeg(
                satellite, sun,
                Vector3(-1.0, 0.0, 0.0)
            ),
            180.0, 1.0e-12, "Opposite phase failed."
        );
    }

    void testLambertianPhase()
    {
        requireNear(
            Phase::lambertianPhaseFunction(0.0),
            1.0, 1.0e-12, "Full phase failed."
        );

        requireNear(
            Phase::lambertianPhaseFunction(60.0),
            0.608997781044,
            1.0e-10, "60-degree phase failed."
        );

        requireNear(
            Phase::lambertianPhaseFunction(90.0),
            1.0 / PI,
            1.0e-12, "90-degree phase failed."
        );

        requireNear(
            Phase::lambertianPhaseFunction(180.0),
            0.0, 1.0e-12, "Zero illumination phase failed."
        );
    }

    void testPhaseMonotonicity()
    {
        double previous = 1.0;

        for (int angle = 1; angle <= 180; ++angle)
        {
            const double current =
                Phase::lambertianPhaseFunction(
                    static_cast<double>(angle)
                );

            require(
                current >= 0.0 && current <= previous,
                "Phase function is not monotonic."
            );

            previous = current;
        }
    }

    void testNearExtremePhase()
    {
        const double phase =
            Phase::lambertianPhaseFunction(179.999999);

        require(
            std::isfinite(phase) &&
            phase > 0.0 &&
            phase < 1.0e-20,
            "Near-180-degree phase lost precision."
        );
    }

    void testPhaseMagnitudeLoss()
    {
        requireNear(
            Phase::calculatePhaseMagnitudeLoss(0.0),
            0.0, 1.0e-12, "Incorrect full phase loss."
        );

        requireNear(
            Phase::calculatePhaseMagnitudeLoss(90.0),
            2.5 * std::log10(PI),
            1.0e-12, "Incorrect quadrature loss."
        );

        require(
            std::isinf(
                Phase::calculatePhaseMagnitudeLoss(180.0)
            ),
            "Zero phase flux must produce infinite magnitude."
        );
    }

    void testInvalidPhase()
    {
        requireThrows<std::invalid_argument>(
            [] { Phase::lambertianPhaseFunction(-1.0); },
            "Negative phase accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Phase::lambertianPhaseFunction(181.0); },
            "Phase above 180 degrees accepted."
        );

        requireThrows<std::invalid_argument>(
            []
            {
                const Vector3 zero(0.0, 0.0, 0.0);

                Phase::calculatePhaseAngleDeg(
                    zero,
                    zero,
                    Vector3(1.0, 0.0, 0.0)
                );
            },
            "Zero direction vector accepted."
        );
    }

    // ====================================
    // 6. Atmospheric Extinction
    // ====================================

    void testAirMass()
    {
        requireNear(
            Atmosphere::calculateAirMass(90.0),
            1.0, 1.0e-12, "Zenith air mass failed."
        );

        requireNear(
            Atmosphere::calculateAirMass(30.0),
            1.994, 0.002, "30-degree air mass failed."
        );

        requireNear(
            Atmosphere::calculateAirMass(0.0),
            37.920, 0.002, "Horizon air mass failed."
        );
    }

    void testAirMassMonotonicity()
    {
        double previous =
            Atmosphere::calculateAirMass(0.0);

        for (int altitude = 1; altitude <= 90; ++altitude)
        {
            const double current =
                Atmosphere::calculateAirMass(
                    static_cast<double>(altitude)
                );

            require(
                current >= 1.0 && current <= previous,
                "Air mass is not monotonic."
            );

            previous = current;
        }
    }

    void testExtinctionMagnitude()
    {
        requireNear(
            Atmosphere::calculateExtinctionMagnitude(
                2.0, 0.2
            ),
            0.4, 1.0e-12,
            "Incorrect extinction magnitude."
        );

        requireNear(
            Atmosphere::applyExtinction(
                5.0, 90.0, 0.2
            ),
            5.2, 1.0e-12,
            "Magnitude extinction failed."
        );

        requireNear(
            Atmosphere::calculateExtinctionAtAltitude(
                10.0, 0.0
            ),
            0.0, 1.0e-12,
            "Zero extinction coefficient failed."
        );
    }

    void testAtmosphericTransmission()
    {
        requireNear(
            Atmosphere::calculateTransmission(0.0),
            1.0, 1.0e-12,
            "Zero extinction transmission failed."
        );

        requireNear(
            Atmosphere::calculateTransmission(5.0),
            0.01, 1.0e-12,
            "Five-magnitude transmission failed."
        );

        requireNear(
            Atmosphere::applyExtinctionToFlux(
                1.0e-10, 90.0, 0.2
            ),
            1.0e-10 * std::pow(10.0, -0.08),
            1.0e-22,
            "Atmospheric flux correction failed."
        );
    }

    void testInvalidAtmosphere()
    {
        requireThrows<std::invalid_argument>(
            [] { Atmosphere::calculateAirMass(-1.0); },
            "Negative altitude accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Atmosphere::calculateAirMass(91.0); },
            "Altitude above 90 degrees accepted."
        );

        requireThrows<std::invalid_argument>(
            []
            {
                Atmosphere::calculateExtinctionMagnitude(
                    1.0, -0.2
                );
            },
            "Negative extinction coefficient accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Atmosphere::calculateTransmission(-1.0); },
            "Negative extinction magnitude accepted."
        );
    }

    // ====================================
    // 7. Brightness Calculator
    // ====================================

    void testReferenceFlux()
    {
        const Properties property(10001, PI, 0.3);

        // 등가 구 반지름 1m
        // 기하학적 반사율 0.2
        // 관측 거리 1000km
        const double flux =
            Calculator::calculateRelativeFlux(
                property,
                1000.0,
                AU,
                1.0,
                1.0
            );

        requireNear(
            flux, 2.0e-13, 1.0e-25,
            "Reference flux failed."
        );

        const double magnitude =
            Calculator::fluxToMagnitude(flux);

        requireNear(
            magnitude,
            -26.74 - 2.5 * std::log10(2.0e-13),
            1.0e-10,
            "Reference magnitude failed."
        );

        std::cout
            << "       Reference flux: " << flux << '\n'
            << "       Reference magnitude: "
            << magnitude << '\n';
    }

    void testObserverDistanceLaw()
    {
        const Properties property(10001, 10.0, 0.3);

        const double nearFlux =
            Calculator::calculateRelativeFlux(
                property, 500.0, AU, 1.0, 1.0
            );

        const double farFlux =
            Calculator::calculateRelativeFlux(
                property, 1000.0, AU, 1.0, 1.0
            );

        requireNear(
            nearFlux / farFlux,
            4.0, 1.0e-10,
            "Observer inverse-square law failed."
        );

        requireNear(
            Calculator::fluxToMagnitude(farFlux) -
            Calculator::fluxToMagnitude(nearFlux),
            5.0 * std::log10(2.0),
            1.0e-10,
            "Distance magnitude law failed."
        );
    }

    void testSolarDistanceLaw()
    {
        const Properties property(10001, 10.0, 0.3);

        const double nearFlux =
            Calculator::calculateRelativeFlux(
                property, 500.0, AU, 1.0, 1.0
            );

        const double farFlux =
            Calculator::calculateRelativeFlux(
                property, 500.0, 2.0 * AU, 1.0, 1.0
            );

        requireNear(
            nearFlux / farFlux,
            4.0, 1.0e-10,
            "Solar inverse-square law failed."
        );
    }

    void testAreaAndReflectance()
    {
        const Properties original(10001, 10.0, 0.3);
        const Properties larger(10001, 20.0, 0.3);
        const Properties brighter(10001, 10.0, 0.6);

        const auto flux = [](const Properties& property)
        {
            return Calculator::calculateRelativeFlux(
                property, 500.0, AU, 1.0, 1.0
            );
        };

        requireNear(
            flux(larger) / flux(original),
            2.0, 1.0e-10,
            "Area scaling failed."
        );

        requireNear(
            flux(brighter) / flux(original),
            2.0, 1.0e-10,
            "Reflectance scaling failed."
        );
    }

    void testPhaseAndIlluminationScaling()
    {
        const Properties property(10001, 10.0, 0.3);

        const double fullFlux =
            Calculator::calculateRelativeFlux(
                property, 500.0, AU, 1.0, 1.0
            );

        const double reducedFlux =
            Calculator::calculateRelativeFlux(
                property, 500.0, AU, 0.5, 0.25
            );

        requireNear(
            reducedFlux / fullFlux,
            0.125, 1.0e-12,
            "Phase and illumination scaling failed."
        );
    }

    void testZeroReflectedFlux()
    {
        const Properties property(10001, 10.0, 0.3);
        const Properties black(10001, 10.0, 0.0);

        require(
            Calculator::calculateRelativeFlux(
                property, 500.0, AU, 1.0, 0.0
            ) == 0.0,
            "Umbra must have zero reflected sunlight."
        );

        require(
            Calculator::calculateRelativeFlux(
                property, 500.0, AU, 0.0, 1.0
            ) == 0.0,
            "Zero phase must have zero flux."
        );

        require(
            Calculator::calculateRelativeFlux(
                black, 500.0, AU, 1.0, 1.0
            ) == 0.0,
            "Zero reflectance must have zero flux."
        );

        require(
            std::isinf(Calculator::fluxToMagnitude(0.0)),
            "Zero flux magnitude must be infinite."
        );
    }

    void testMagnitudeRoundTrip()
    {
        const std::vector<double> magnitudes{
            -26.74, -10.0, 0.0, 5.0, 10.0, 30.0
        };

        for (const double magnitude : magnitudes)
        {
            const double flux =
                Calculator::magnitudeToFlux(magnitude);

            requireNear(
                Calculator::fluxToMagnitude(flux),
                magnitude,
                1.0e-10,
                "Magnitude round-trip failed."
            );
        }

        const double ratio =
            Calculator::magnitudeToFlux(0.0) /
            Calculator::magnitudeToFlux(5.0);

        requireNear(
            ratio, 100.0, 1.0e-10,
            "Pogson magnitude scale failed."
        );
    }

    void testInvalidBrightnessInputs()
    {
        const Properties property(10001, 10.0, 0.3);

        requireThrows<std::invalid_argument>(
            [&]
            {
                Calculator::calculateRelativeFlux(
                    property, 0.0, AU, 1.0, 1.0
                );
            },
            "Zero distance accepted."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                Calculator::calculateRelativeFlux(
                    property, 500.0, AU, 1.1, 1.0
                );
            },
            "Invalid phase fraction accepted."
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                Calculator::calculateRelativeFlux(
                    property, 500.0, AU, 1.0, -0.1
                );
            },
            "Invalid illumination fraction accepted."
        );

        requireThrows<std::invalid_argument>(
            [] { Calculator::fluxToMagnitude(-1.0); },
            "Negative flux accepted."
        );
    }

    void testInvalidBrightnessConfig()
    {
        SatelliteBrightnessConfig config;

        config.extinctionCoefficient = -1.0;

        requireThrows<std::invalid_argument>(
            [&] { Calculator calculator(config); },
            "Invalid extinction config accepted."
        );

        config = {};
        config.minimumSatelliteAltitudeDeg = 91.0;

        requireThrows<std::invalid_argument>(
            [&] { Calculator calculator(config); },
            "Invalid altitude config accepted."
        );

        config = {};
        config.limitingMagnitude =
            std::numeric_limits<double>::quiet_NaN();

        requireThrows<std::invalid_argument>(
            [&] { Calculator calculator(config); },
            "Invalid magnitude config accepted."
        );
    }

    // ====================================
    // 8. Earth Shadow
    // ====================================

    void testEarthShadow()
    {
        const Vector3 sun(AU, 0.0, 0.0);

        const auto sunlit = EclipseCalculator::calculate(
            Vector3(7000.0, 0.0, 0.0),
            sun,
            BASE_TIME
        );

        const auto umbra = EclipseCalculator::calculate(
            Vector3(-7000.0, 0.0, 0.0),
            sun,
            BASE_TIME
        );

        require(sunlit.type == EclipseType::Sunlit,
            "Expected sunlit satellite.");

        require(umbra.type == EclipseType::Umbra,
            "Expected umbra satellite.");

        requireNear(
            sunlit.illuminationFraction,
            1.0, 1.0e-12,
            "Sunlit fraction failed."
        );

        requireNear(
            umbra.illuminationFraction,
            0.0, 1.0e-12,
            "Umbra fraction failed."
        );
    }

    // ====================================
    // 9. Brightness Interference Analyzer
    // ====================================

    void testFullyBrightInterval()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0
                );
            }
        );

        require(result.hasCompleteCoverage(),
            "Complete brightness coverage failed.");

        require(result.totalEvaluations == 20,
            "Incorrect evaluation count.");

        requireNear(
            result.getBrightOverlapSeconds(),
            20.0, 1.0e-12,
            "Fully bright interval failed."
        );

        requireNear(
            result.getBrightInterferencePercentage(),
            100.0 / 3.0,
            1.0e-10,
            "Incorrect brightness percentage."
        );
    }

    void testPartialBrightInterval()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                const double seconds = secondsAt(time);

                const double magnitude =
                    seconds >= 15.0 && seconds < 25.0
                        ? 4.0 : 12.0;

                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, magnitude
                );
            }
        );

        requireNear(
            result.getBrightOverlapSeconds(),
            10.0, 1.0e-12,
            "Partial brightness interval failed."
        );

        requireNear(
            result.getBrightFractionOfGeometricOverlap(),
            0.5, 1.0e-12,
            "Incorrect bright fraction."
        );

        require(result.mergedBrightIntervals.size() == 1,
            "Expected one merged bright interval.");

        require(
            result.mergedBrightIntervals.front().startTime ==
                timeAt(15.0),
            "Incorrect bright interval start."
        );

        require(
            result.mergedBrightIntervals.front().endTime ==
                timeAt(25.0),
            "Incorrect bright interval end."
        );
    }

    void testFaintInterval()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 12.0
                );
            }
        );

        require(!result.hasBrightInterference(),
            "Faint satellite marked as bright.");

        require(result.intervalResults[0].faintSamples == 20,
            "Incorrect faint sample count.");

        require(result.hasCompleteCoverage(),
            "Faint satellite must remain covered.");

        requireNear(
            result.getBrightOverlapSeconds(),
            0.0, 1.0e-12,
            "Faint overlap must be zero."
        );
    }

    void testUmbraInterval()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0, 0.0
                );
            }
        );

        require(result.intervalResults[0].umbraSamples == 20,
            "Incorrect umbra sample count.");

        require(!result.hasBrightInterference(),
            "Umbra produced bright interference.");

        require(!result.getBrightestMagnitude().has_value(),
            "Umbra must have no finite brightest magnitude.");
    }

    void testMultipleSatelliteMerge()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {
                makeInterval(10001, 10.0, 30.0),
                makeInterval(10002, 24.0, 40.0)
            }
        );

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0
                );
            }
        );

        requireNear(
            result.getRawBrightOverlapSeconds(),
            36.0, 1.0e-12,
            "Incorrect raw bright overlap."
        );

        requireNear(
            result.getBrightOverlapSeconds(),
            30.0, 1.0e-12,
            "Incorrect merged bright overlap."
        );

        requireNear(
            result.getDuplicateBrightOverlapSeconds(),
            6.0, 1.0e-12,
            "Incorrect duplicate bright overlap."
        );

        require(result.getBrightSatelliteCount() == 2,
            "Incorrect bright satellite count.");

        std::cout
            << "       Raw bright overlap: "
            << result.getRawBrightOverlapSeconds() << " s\n"
            << "       Merged bright overlap: "
            << result.getBrightOverlapSeconds() << " s\n"
            << "       Duplicate bright overlap: "
            << result.getDuplicateBrightOverlapSeconds()
            << " s\n";
    }

    void testMissingProperties()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        auto catalog = makeCatalog();
        catalog.erase(10002);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {
                makeInterval(10001, 10.0, 30.0),
                makeInterval(10002, 24.0, 40.0)
            }
        );

        const auto result = analyzer.analyze(
            geometric,
            catalog,
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0
                );
            }
        );

        requireNear(
            result.getBrightOverlapSeconds(),
            20.0, 1.0e-12,
            "Incorrect known bright overlap."
        );

        requireNear(
            result.getUnknownOverlapSeconds(),
            16.0, 1.0e-12,
            "Incorrect unknown overlap."
        );

        require(result.totalEvaluations == 20,
            "Missing properties must not be evaluated.");

        require(!result.hasCompleteCoverage(),
            "Missing properties marked as complete.");

        require(result.hasQualityWarnings(),
            "Missing properties warning was lost.");
    }

    void testStrictPhotometricCatalog()
    {
        BrightnessInterferenceConfig config;
        config.requirePhotometricProperties = true;

        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    geometric,
                    Analyzer::PhotometricCatalog{},
                    [&](const Properties& property,
                        const TimePoint& time)
                    {
                        return makeBrightnessSample(
                            property, time,
                            config.brightnessConfig, 4.0
                        );
                    }
                );
            },
            "Missing strict properties were accepted."
        );
    }

    void testFractionalSampling()
    {
        BrightnessInterferenceConfig config;
        config.samplingStepSeconds = 1.0;

        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 12.5)}
        );

        std::vector<double> sampleTimes;

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                sampleTimes.push_back(secondsAt(time));

                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0
                );
            }
        );

        require(result.totalEvaluations == 3,
            "Incorrect fractional sampling count.");

        requireNear(
            result.getBrightOverlapSeconds(),
            2.5, 1.0e-12,
            "Fractional interval duration failed."
        );

        requireNear(
            sampleTimes[0], 10.5, 1.0e-12,
            "Incorrect first midpoint."
        );

        requireNear(
            sampleTimes[1], 11.5, 1.0e-12,
            "Incorrect second midpoint."
        );

        requireNear(
            sampleTimes[2], 12.25, 1.0e-12,
            "Incorrect final midpoint."
        );
    }

    void testNoGeometricInterference()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric =
            makeGeometricResult(0.0, 60.0, {});

        const auto result = analyzer.analyze(
            geometric,
            Analyzer::PhotometricCatalog{},
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0
                );
            }
        );

        require(result.totalEvaluations == 0,
            "Empty geometry must not be evaluated.");

        require(!result.hasBrightInterference(),
            "Empty geometry produced interference.");

        require(result.hasCompleteCoverage(),
            "Complete empty geometry coverage failed.");
    }

    void testIncompleteGeometricCoverage()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        auto geometric =
            makeGeometricResult(0.0, 60.0, {});

        geometric.coverage.clear();

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, 4.0
                );
            }
        );

        require(!result.hasCompleteCoverage(),
            "Incomplete geometry was marked as complete.");

        require(result.hasQualityWarnings(),
            "Incomplete geometry warning was lost.");
    }

    void testEvaluationBudget()
    {
        BrightnessInterferenceConfig config;
        config.maxEvaluations = 5;

        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        requireThrows<std::runtime_error>(
            [&]
            {
                analyzer.analyze(
                    geometric,
                    makeCatalog(),
                    [&](const Properties& property,
                        const TimePoint& time)
                    {
                        return makeBrightnessSample(
                            property, time,
                            config.brightnessConfig, 4.0
                        );
                    }
                );
            },
            "Evaluation budget was not enforced."
        );
    }

    void testInvalidSampleIdentity()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        const auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        requireThrows<std::runtime_error>(
            [&]
            {
                analyzer.analyze(
                    geometric,
                    makeCatalog(),
                    [&](const Properties& property,
                        const TimePoint& time)
                    {
                        auto sample = makeBrightnessSample(
                            property, time,
                            config.brightnessConfig, 4.0
                        );

                        sample.noradId = 99999;

                        return sample;
                    }
                );
            },
            "Invalid sample identity accepted."
        );
    }

    void testInvalidGeometricResult()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        auto geometric = makeGeometricResult(
            0.0, 60.0,
            {makeInterval(10001, 10.0, 30.0)}
        );

        geometric.mergedIntervals.clear();

        requireThrows<std::invalid_argument>(
            [&]
            {
                analyzer.analyze(
                    geometric,
                    makeCatalog(),
                    [&](const Properties& property,
                        const TimePoint& time)
                    {
                        return makeBrightnessSample(
                            property, time,
                            config.brightnessConfig, 4.0
                        );
                    }
                );
            },
            "Invalid geometric merge accepted."
        );
    }

    void testSessionBrightness()
    {
        const BrightnessInterferenceConfig config;
        const Analyzer analyzer(config);

        SessionInterferenceResult geometric;

        geometric.sessionId = "SESSION-1";
        geometric.sessionName = "Brightness Test";

        geometric.exposureResults.push_back(
            makeGeometricResult(
                0.0, 60.0,
                {makeInterval(10001, 10.0, 30.0)}
            )
        );

        geometric.exposureResults.push_back(
            makeGeometricResult(
                70.0, 130.0,
                {makeInterval(10001, 80.0, 90.0, "EXP-2")},
                "EXP-2"
            )
        );

        const auto result = analyzer.analyze(
            geometric,
            makeCatalog(),
            [&](const Properties& property, const TimePoint& time)
            {
                const double magnitude =
                    secondsAt(time) < 60.0 ? 4.0 : 12.0;

                return makeBrightnessSample(
                    property, time,
                    config.brightnessConfig, magnitude
                );
            }
        );

        require(result.getExposureCount() == 2,
            "Incorrect session exposure count.");

        require(result.getBrightAffectedExposureCount() == 1,
            "Incorrect bright affected count.");

        require(result.totalEvaluations == 30,
            "Incorrect session evaluation count.");

        requireNear(
            result.getTotalExposureSeconds(),
            120.0, 1.0e-12,
            "Incorrect session exposure duration."
        );

        requireNear(
            result.getTotalGeometricOverlapSeconds(),
            30.0, 1.0e-12,
            "Incorrect session geometric overlap."
        );

        requireNear(
            result.getTotalBrightOverlapSeconds(),
            20.0, 1.0e-12,
            "Incorrect session bright overlap."
        );

        requireNear(
            result.getBrightInterferencePercentage(),
            100.0 / 6.0, 1.0e-10,
            "Incorrect session brightness percentage."
        );

        requireNear(
            result.getBrightAffectedExposureRatio(),
            0.5, 1.0e-12,
            "Incorrect bright affected ratio."
        );

        require(result.hasCompleteCoverage(),
            "Session brightness coverage failed.");
    }

    // ====================================
    // 10. 실제 ISS OMM Integration
    // ====================================

    void testISSBrightnessIntegration()
    {
        const auto records = OMMParser::loadFromFile(
            "data/samples/iss.csv"
        );

        require(!records.empty(),
            "ISS OMM data is empty.");

        SGP4Propagator propagator;
        propagator.initialize(records.front());

        const Observer observer(
            "ISS Test Observer",
            GeodeticCoordinate{36.8151, 127.1139, 0.0}
        );

        const auto time = TimeUtils::parseISO8601(
            "2026-11-26T10:49:09Z"
        );

        const Properties properties(
            25544,
            100.0,
            0.3,
            PhotometricPropertySource::Assumed
        );

        SatelliteBrightnessConfig config;
        config.requireDarkSky = false;

        const Calculator calculator(config);

        const auto result = calculator.calculate(
            propagator, observer, properties, time
        );

        require(result.noradId == 25544,
            "Incorrect ISS identity.");

        require(result.timestamp == time,
            "Incorrect ISS timestamp.");

        require(result.observerDistanceKm > 0.0,
            "Invalid ISS observer distance.");

        require(result.sunDistanceKm > 0.0,
            "Invalid ISS solar distance.");

        require(
            result.phaseAngleDeg >= 0.0 &&
            result.phaseAngleDeg <= 180.0,
            "Invalid ISS phase angle."
        );

        require(
            result.phaseFunction >= 0.0 &&
            result.phaseFunction <= 1.0,
            "Invalid ISS phase function."
        );

        require(
            result.getIlluminationFraction() >= 0.0 &&
            result.getIlluminationFraction() <= 1.0,
            "Invalid ISS illumination."
        );

        require(result.aboveHorizon,
            "ISS must be above the horizon.");

        require(result.airMass.has_value(),
            "ISS air mass was not calculated.");

        require(result.usesAssumedProperties(),
            "Assumed property warning was lost.");

        require(result.hasQualityWarnings(),
            "Model quality warning was lost.");

        if (result.hasReflectedSunlight())
        {
            require(result.hasFiniteApparentMagnitude(),
                "Expected finite ISS magnitude.");

            requireNear(
                result.apparentMagnitude.value(),
                result.intrinsicApparentMagnitude +
                    result.atmosphericExtinctionMagnitude,
                1.0e-10,
                "ISS extinction correction failed."
            );
        }
        else
        {
            require(!result.isBrightnessCandidate(),
                "No reflected sunlight marked as bright.");
        }

        std::cout
            << "       ISS range: "
            << result.observerDistanceKm << " km\n"
            << "       ISS phase angle: "
            << result.phaseAngleDeg << " deg\n"
            << "       ISS phase function: "
            << result.phaseFunction << '\n'
            << "       ISS illumination: "
            << result.getIlluminationFraction() << '\n'
            << "       ISS air mass: "
            << result.airMass.value() << '\n'
            << "       ISS extinction: "
            << result.atmosphericExtinctionMagnitude << '\n'
            << "       ISS model magnitude: "
            << result.apparentMagnitude.value_or(
                std::numeric_limits<double>::infinity()
            ) << '\n';
    }

    void testISSExposureIntegration()
    {
        const auto records = OMMParser::loadFromFile(
            "data/samples/iss.csv"
        );

        require(!records.empty(),
            "ISS OMM data is empty.");

        SGP4Propagator propagator;
        propagator.initialize(records.front());

        const Observer observer(
            "ISS Test Observer",
            GeodeticCoordinate{36.8151, 127.1139, 0.0}
        );

        const auto catalog = TargetCatalogParser::loadFromFile(
            "data/samples/astronomical_targets.csv"
        );

        const auto& target = catalog.getById("M31");

        const auto start = TimeUtils::parseISO8601(
            "2026-11-26T10:49:05Z"
        );

        const auto end = TimeUtils::parseISO8601(
            "2026-11-26T10:49:25Z"
        );

        const FOVCrossingAnalyzer crossingAnalyzer;

        const auto crossing = crossingAnalyzer.analyze(
            propagator,
            observer,
            target,
            FieldOfView::circular(60.0),
            "ISS",
            start,
            end
        );

        const ExposureInterval exposure(
            "ISS-EXP",
            "M31",
            start,
            end
        );

        const ExposureInterferenceAnalyzer exposureAnalyzer;

        const auto geometric = exposureAnalyzer.analyze(
            exposure,
            {crossing},
            {25544}
        );

        BrightnessInterferenceConfig config;
        config.samplingStepSeconds = 1.0;
        config.brightnessConfig.requireDarkSky = false;

        const Analyzer analyzer(config);

        const Analyzer::PhotometricCatalog properties{
            {
                25544,
                Properties(25544, 100.0, 0.3)
            }
        };

        Analyzer::PropagatorCatalog propagators;

        propagators.emplace(25544, propagator);

        const auto result = analyzer.analyze(
            geometric,
            properties,
            propagators,
            observer
        );

        requireNear(
            result.getGeometricOverlapSeconds(),
            14.25, 0.02,
            "ISS geometric overlap changed."
        );

        require(result.totalEvaluations == 15,
            "Incorrect ISS brightness evaluation count.");

        require(
            result.getBrightOverlapSeconds() >= 0.0 &&
            result.getBrightOverlapSeconds() <=
                result.getGeometricOverlapSeconds() + 1.0e-9,
            "ISS brightness overlap exceeds geometry."
        );

        requireNear(
            result.getUnknownOverlapSeconds(),
            0.0, 1.0e-12,
            "Unexpected ISS unknown overlap."
        );

        require(result.hasCompleteCoverage(),
            "ISS brightness coverage failed.");

        require(result.hasQualityWarnings(),
            "ISS approximation warning was lost.");

        std::cout
            << "       ISS geometric overlap: "
            << result.getGeometricOverlapSeconds() << " s\n"
            << "       ISS bright overlap: "
            << result.getBrightOverlapSeconds() << " s\n"
            << "       ISS brightness interference: "
            << result.getBrightInterferencePercentage()
            << "%\n"
            << "       ISS evaluations: "
            << result.totalEvaluations << '\n'
            << "       Brightness analysis: "
            << result.executionMilliseconds << " ms\n";
    }
}

// ====================================
// 11. Main
// ====================================

int main()
{
    std::cout
        << std::setprecision(12)
        << "====================================\n"
        << "ORBIT-Lab Satellite Brightness Test\n"
        << "====================================\n\n";

    runTest("Photometric properties", testPhotometricProperties);
    runTest("Photometric property source", testPropertySource);
    runTest("Non-reflective property", testNonReflectiveProperty);
    runTest("Invalid properties", testInvalidProperties);

    runTest("Solar phase geometry", testPhaseGeometry);
    runTest("Lambertian phase function", testLambertianPhase);
    runTest("Phase monotonicity", testPhaseMonotonicity);
    runTest("Near-extreme phase stability", testNearExtremePhase);
    runTest("Phase magnitude loss", testPhaseMagnitudeLoss);
    runTest("Invalid phase rejection", testInvalidPhase);

    runTest("Air mass", testAirMass);
    runTest("Air mass monotonicity", testAirMassMonotonicity);
    runTest("Extinction magnitude", testExtinctionMagnitude);
    runTest("Atmospheric transmission", testAtmosphericTransmission);
    runTest("Invalid atmosphere", testInvalidAtmosphere);

    runTest("Reference relative flux", testReferenceFlux);
    runTest("Observer distance law", testObserverDistanceLaw);
    runTest("Solar distance law", testSolarDistanceLaw);
    runTest("Area and reflectance", testAreaAndReflectance);
    runTest("Phase and illumination scaling", testPhaseAndIlluminationScaling);
    runTest("Zero reflected flux", testZeroReflectedFlux);
    runTest("Magnitude round trip", testMagnitudeRoundTrip);
    runTest("Invalid brightness inputs", testInvalidBrightnessInputs);
    runTest("Invalid brightness config", testInvalidBrightnessConfig);

    runTest("Earth shadow integration", testEarthShadow);

    runTest("Fully bright interval", testFullyBrightInterval);
    runTest("Partial bright interval", testPartialBrightInterval);
    runTest("Faint interval", testFaintInterval);
    runTest("Umbra interval", testUmbraInterval);
    runTest("Multiple satellite merge", testMultipleSatelliteMerge);
    runTest("Missing photometric properties", testMissingProperties);
    runTest("Strict photometric catalog", testStrictPhotometricCatalog);
    runTest("Fractional midpoint sampling", testFractionalSampling);
    runTest("No geometric interference", testNoGeometricInterference);
    runTest("Incomplete geometric coverage", testIncompleteGeometricCoverage);
    runTest("Evaluation budget", testEvaluationBudget);
    runTest("Invalid sample identity", testInvalidSampleIdentity);
    runTest("Invalid geometric result", testInvalidGeometricResult);
    runTest("Session brightness analysis", testSessionBrightness);

    runTest("ISS brightness integration", testISSBrightnessIntegration);
    runTest("ISS exposure integration", testISSExposureIntegration);

    std::cout
        << "\n====================================\n"
        << "Total tests : " << passedTests + failedTests << '\n'
        << "Passed      : " << passedTests << '\n'
        << "Failed      : " << failedTests << '\n'
        << "Result      : "
        << (failedTests == 0 ? "PASS" : "FAIL")
        << "\n====================================\n";

    return failedTests == 0 ? 0 : 1;
}