#include "Config.h"

#include <Windows.h>

#include <algorithm>

namespace FTTT
{
    Config LoadConfig(const std::filesystem::path& a_path)
    {
        Config config;
        const auto path = a_path.wstring();
        config.enabled = GetPrivateProfileIntW(L"General", L"bEnableMod", 1, path.c_str()) != 0;
        config.language = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"General", L"iLanguage", 0, path.c_str())), 0, 1);
        config.loggingEnabled = GetPrivateProfileIntW(L"General", L"bEnableLogging", 1, path.c_str()) != 0;
        config.debugLogging = GetPrivateProfileIntW(L"General", L"bDebugMode", 0, path.c_str()) != 0;
        config.travelCostsEnabled = GetPrivateProfileIntW(L"TravelCosts", L"bEnabled", 1, path.c_str()) != 0;
        config.baseTravelFare = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelCosts", L"iBaseFare", 5, path.c_str())), 0, 500);
        config.goldPer1000WorldUnits = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelCosts", L"iGoldPer1000WorldUnits", 1, path.c_str())), 0, 50);
        config.riskPreviewEnabled = GetPrivateProfileIntW(L"TravelRisk", L"bEnabled", 1, path.c_str()) != 0;
        config.travelEventsEnabled = GetPrivateProfileIntW(L"TravelEvents", L"bEnabled", 1, path.c_str()) != 0;
        config.hostileEncountersEnabled = GetPrivateProfileIntW(L"TravelEvents", L"bHostileEncounters", 1, path.c_str()) != 0;
        config.eventTestMode = GetPrivateProfileIntW(L"TravelEvents", L"bTestMode", 0, path.c_str()) != 0;
        config.eventTestIndex = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelEvents", L"iTestEvent", 0, path.c_str())), 0, 25);
        config.eventPriceIncreasePerLevelPercent = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelEvents", L"iPriceIncreasePerLevelPercent", 2, path.c_str())), 0, 10);
        config.resumePromptDelaySeconds = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelEvents", L"iResumePromptDelaySeconds", 10, path.c_str())), 5, 60);
        config.baseRiskPercent = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelRisk", L"iBaseRiskPercent", 5, path.c_str())), 0, 100);
        config.nightRiskModifier = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelRisk", L"iNightModifier", 15, path.c_str())), 0, 100);
        config.weatherRiskModifier = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelRisk", L"iWeatherModifier", 10, path.c_str())), 0, 100);
        config.riskPer10000WorldUnits = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelRisk", L"iRiskPer10000WorldUnits", 1, path.c_str())), 0, 100);
        config.maximumRiskPercent = (std::clamp)(static_cast<int>(GetPrivateProfileIntW(L"TravelRisk", L"iMaximumRiskPercent", 75, path.c_str())), 0, 100);
        return config;
    }

    bool SaveConfig(const std::filesystem::path& a_path, const Config& a_config)
    {
        const auto path = a_path.wstring();
        const auto write = [&path](const wchar_t* a_section, const wchar_t* a_key, bool a_value) {
            return WritePrivateProfileStringW(a_section, a_key, a_value ? L"1" : L"0", path.c_str()) != FALSE;
        };

        const auto writeInt = [&path](const wchar_t* a_section, const wchar_t* a_key, int a_value) {
            const auto value = std::to_wstring((std::max)(0, a_value));
            return WritePrivateProfileStringW(a_section, a_key, value.c_str(), path.c_str()) != FALSE;
        };

        const bool saved = write(L"General", L"bEnableMod", a_config.enabled) &&
                           writeInt(L"General", L"iLanguage", a_config.language) &&
                           write(L"General", L"bEnableLogging", a_config.loggingEnabled) &&
                           write(L"General", L"bDebugMode", a_config.debugLogging) &&
                           write(L"TravelCosts", L"bEnabled", a_config.travelCostsEnabled) &&
                           writeInt(L"TravelCosts", L"iBaseFare", a_config.baseTravelFare) &&
                           writeInt(L"TravelCosts", L"iGoldPer1000WorldUnits", a_config.goldPer1000WorldUnits) &&
                           write(L"TravelRisk", L"bEnabled", a_config.riskPreviewEnabled) &&
                           write(L"TravelEvents", L"bEnabled", a_config.travelEventsEnabled) &&
                           write(L"TravelEvents", L"bHostileEncounters", a_config.hostileEncountersEnabled) &&
                           write(L"TravelEvents", L"bTestMode", a_config.eventTestMode) &&
                           writeInt(L"TravelEvents", L"iTestEvent", (std::clamp)(a_config.eventTestIndex, 0, 25)) &&
                           writeInt(L"TravelEvents", L"iPriceIncreasePerLevelPercent", a_config.eventPriceIncreasePerLevelPercent) &&
                           writeInt(L"TravelEvents", L"iResumePromptDelaySeconds", (std::clamp)(a_config.resumePromptDelaySeconds, 5, 60)) &&
                           writeInt(L"TravelRisk", L"iBaseRiskPercent", a_config.baseRiskPercent) &&
                           writeInt(L"TravelRisk", L"iNightModifier", a_config.nightRiskModifier) &&
                           writeInt(L"TravelRisk", L"iWeatherModifier", a_config.weatherRiskModifier) &&
                           writeInt(L"TravelRisk", L"iRiskPer10000WorldUnits", a_config.riskPer10000WorldUnits) &&
                           writeInt(L"TravelRisk", L"iMaximumRiskPercent", a_config.maximumRiskPercent);
        return saved;
    }
}
