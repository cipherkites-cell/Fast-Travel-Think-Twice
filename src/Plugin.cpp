#include "Config.h"
#include "MapTravelHook.h"
#include "Menu.h"
#include "TravelState.h"

#include <SKSE/SKSE.h>

#include <filesystem>
#include <memory>

namespace
{
    FTTT::Config g_config;
    FTTT::TravelState g_travelState;
    bool g_supportedRuntime{};
    std::filesystem::path g_configPath;

    void ApplySettings(const FTTT::Config& a_config)
    {
        FTTT::SetObserverEnabled(a_config.enabled);
        FTTT::SetTravelCostConfig(a_config);
        if (!spdlog::default_logger()) {
            return;
        }
        if (!a_config.loggingEnabled) {
            spdlog::default_logger()->set_level(spdlog::level::off);
        } else {
            spdlog::default_logger()->set_level(a_config.debugLogging ? spdlog::level::debug : spdlog::level::info);
        }
    }

    void OnMessage(SKSE::MessagingInterface::Message* a_message)
    {
        if (!a_message) {
            return;
        }

        switch (a_message->type) {
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            g_travelState.Reset();
            FTTT::ResetPendingTravelEncounter();
            logger::info("Transient travel state reset after load/new game.");
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            if (g_supportedRuntime) {
                if (FTTT::InstallMapTravelHook()) {
                    logger::info("FastTravelConfirmCallback::Run vtable hook installed.");
                } else {
                    logger::error("FastTravelConfirmCallback::Run hook installation failed.");
                }
            }
            if (FTTT::Menu::Register(g_config, g_configPath, ApplySettings)) {
                logger::info("SKSE Menu Framework settings section registered.");
            } else {
                logger::info("SKSE Menu Framework is not available; plugin will continue without its menu.");
            }
            break;
        default:
            break;
        }
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    SKSE::Init(a_skse);

    auto logPath = SKSE::log::log_directory();
    if (!logPath) {
        return false;
    }
    *logPath /= "FastTravelThinkTwice.log";
    auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logPath->string(), true);
    auto log = std::make_shared<spdlog::logger>("FastTravelThinkTwice", std::move(sink));
    log->set_level(spdlog::level::info);
    log->flush_on(spdlog::level::info);
    spdlog::set_default_logger(std::move(log));

    auto pluginDirectory = SKSE::log::log_directory();
    if (!pluginDirectory) {
        logger::error("Could not resolve the SKSE plugin directory.");
        return false;
    }
    *pluginDirectory /= "Plugins";
    std::error_code directoryError;
    std::filesystem::create_directories(*pluginDirectory, directoryError);
    if (directoryError) {
        logger::warn("Could not create plugin config directory: {}", directoryError.message());
    }
    *pluginDirectory /= "FastTravelThinkTwice.ini";
    g_configPath = *pluginDirectory;
    g_config = FTTT::LoadConfig(g_configPath);
    ApplySettings(g_config);

    const auto runtime = REL::Module::get().version();
    logger::info("Fast Travel Think Twice {} loaded; runtime {}.", "0.1.0", runtime.string());
    g_supportedRuntime =
        runtime == REL::Version{ 1, 5, 97, 0 } ||
        runtime == REL::Version{ 1, 6, 1170, 0 } ||
        runtime == REL::Version{ 1, 7, 104, 0 };
    if (!g_supportedRuntime) {
        logger::warn("Unsupported runtime; target is Skyrim SE 1.5.97 or AE 1.6.1170 / 1.7.104 and no travel hook will be installed.");
    }
    if (!g_config.enabled) {
        logger::info("Plugin disabled by INI.");
    }

    const auto messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnMessage)) {
        logger::error("Failed to register SKSE lifecycle listener.");
        return false;
    }

    logger::info("World-map confirmation callback hook and optional menu registration are deferred until game data loads.");
    return true;
}
