#pragma once

#include "Config.h"

namespace FTTT
{
    [[nodiscard]] inline const char* Localized(const Config& a_config, const char* a_english, const char* a_turkish) noexcept
    {
        return a_config.language == 1 ? a_turkish : a_english;
    }
}
