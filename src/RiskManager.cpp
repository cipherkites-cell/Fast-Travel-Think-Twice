#include "RiskManager.h"

#include <algorithm>
#include <cmath>

namespace FTTT
{
    RiskAssessment CalculateRisk(const Config& a_config, const RiskContext& a_context) noexcept
    {
        const auto distanceBands = a_context.distanceWorldUnits > 0.0 ?
                                       static_cast<int>(std::ceil(a_context.distanceWorldUnits / 10000.0)) :
                                       0;
        const auto distanceModifier = distanceBands * (std::max)(0, a_config.riskPer10000WorldUnits);
        const auto rawRisk = (std::max)(0, a_config.baseRiskPercent) +
                             (a_context.night ? (std::max)(0, a_config.nightRiskModifier) : 0) +
                             (a_context.adverseWeather ? (std::max)(0, a_config.weatherRiskModifier) : 0) +
                             distanceModifier;
        const auto maximum = (std::clamp)(a_config.maximumRiskPercent, 0, 100);

        return {
            (std::clamp)(rawRisk, 0, maximum),
            distanceModifier,
            a_context.night,
            a_context.adverseWeather
        };
    }
}
