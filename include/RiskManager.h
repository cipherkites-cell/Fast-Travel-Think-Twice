#pragma once

#include "Config.h"

namespace FTTT
{
    struct RiskContext
    {
        double distanceWorldUnits{};
        bool night{};
        bool adverseWeather{};
    };

    struct RiskAssessment
    {
        int riskPercent{};
        int distanceModifier{};
        bool night{};
        bool adverseWeather{};
    };

    [[nodiscard]] RiskAssessment CalculateRisk(const Config& a_config, const RiskContext& a_context) noexcept;
}
