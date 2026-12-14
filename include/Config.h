#pragma once

#include <filesystem>

namespace FTTT
{
    struct Config
    {
        bool enabled{ true };
        int language{};
        bool loggingEnabled{ true };
        bool debugLogging{ false };
        bool travelCostsEnabled{ true };
        int baseTravelFare{ 5 };
        int goldPer1000WorldUnits{ 1 };
        bool riskPreviewEnabled{ true };
        bool travelEventsEnabled{ true };
        bool hostileEncountersEnabled{ true };
        bool eventTestMode{};
        int eventTestIndex{};
        int eventPriceIncreasePerLevelPercent{ 2 };
        int resumePromptDelaySeconds{ 10 };
        int baseRiskPercent{ 5 };
        int nightRiskModifier{ 15 };
        int weatherRiskModifier{ 10 };
        int riskPer10000WorldUnits{ 1 };
        int maximumRiskPercent{ 75 };
    };

    [[nodiscard]] Config LoadConfig(const std::filesystem::path& a_path);
    [[nodiscard]] bool SaveConfig(const std::filesystem::path& a_path, const Config& a_config);
}
