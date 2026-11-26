
#include "observation/PassPredictor.hpp"
#include "coordinates/CoordinateTransform.hpp"

#include <cmath>
#include <stdexcept>

namespace orbit
{
    PassPredictor::PassPredictor(
        const PassSearchConfig& config
    )
        : config_(config)
    {
        if (!std::isfinite(config_.minElevation) ||
            config_.minElevation < 0.0 ||
            config_.minElevation >= 90.0)
        {
            throw std::invalid_argument(
                "Invalid minimum elevation"
            );
        }

        if (!std::isfinite(config_.stepSeconds) ||
            config_.stepSeconds <= 0.0)
        {
            throw std::invalid_argument(
                "Invalid search step"
            );
        }

        if (!std::isfinite(config_.timeTolerance) ||
            config_.timeTolerance <= 0.0 ||
            config_.timeTolerance >
                config_.stepSeconds)
        {
            throw std::invalid_argument(
                "Invalid time tolerance"
            );
        }
    }

    const PassSearchConfig&
    PassPredictor::getConfig() const
    {
        return config_;
    }

    PassEvent PassPredictor::evaluate(
        const SGP4Propagator& propagator,
        const Observer& observer,
        const TimeUtils::TimePoint& time
    ) const
    {
        // Step 1. Orbit propagation
        const auto teme =
            propagator.propagate(time);

        // Step 2. TEME -> ECEF
        const auto ecef =
            CoordinateTransform::temeToECEF(teme);

        // Step 3. Observer-relative coordinates
        const auto observation =
            CoordinateTransform::ecefToTopocentric(
                ecef.position,
                observer.getLocation()
            );

        return PassEvent{
            time,
            observation
        };
    }

    bool PassPredictor::isVisible(
        const PassEvent& event
    ) const
    {
        return event.observation.elevation
            >= config_.minElevation;
    }
}
