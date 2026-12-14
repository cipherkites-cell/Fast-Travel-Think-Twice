#pragma once

#include "Config.h"

#include <filesystem>

namespace FTTT::Menu
{
    using SettingsChanged = void (*)(const Config&);

    [[nodiscard]] bool Register(Config& a_config, std::filesystem::path a_configPath, SettingsChanged a_changed);
}
