#pragma once

#include "ChineseText.h"
#include "Config.h"

namespace FTTT
{
    // iLanguage 0 = Simplified Chinese (the English literals are looked up in ChineseText.h),
    // iLanguage 1 = the Turkish text that ships with the plugin. Text that is not in the table
    // is shown as written in the sources.
    [[nodiscard]] inline const char* Localized(const Config& a_config, const char* a_english, const char* a_turkish) noexcept
    {
        if (a_config.language == 1) {
            return a_turkish;
        }
        if (const auto* chinese = ChineseText::Lookup(a_english)) {
            return chinese;
        }
        return a_english;
    }
}
