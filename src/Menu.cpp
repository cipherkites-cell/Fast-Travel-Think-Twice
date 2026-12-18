#include "PCH.h"

#include "Menu.h"
#include "MapTravelHook.h"
#include "Localization.h"

#pragma warning(push, 0)
#include <SKSEMenuFramework.h>
#pragma warning(pop)

namespace
{
    FTTT::Config* g_config{};
    std::filesystem::path g_configPath;
    FTTT::Menu::SettingsChanged g_settingsChanged{};
    std::uint32_t g_apiVersion{};

    void SaveAndApply()
    {
        if (!g_config) {
            return;
        }
        if (!FTTT::SaveConfig(g_configPath, *g_config)) {
            logger::warn("Could not save Menu Framework settings to INI.");
        }
        if (g_settingsChanged) {
            g_settingsChanged(*g_config);
        }
    }

    void RenderSettings()
    {
        if (!g_config) {
            return;
        }

        const auto lang = [=](const char* en, const char* tr) { return FTTT::Localized(*g_config, en, tr); };
        static const char* languages[]{ "简体中文", "Türkçe" };
        const char* testEvents[]{
            lang("Bandit toll", "Haydut geçiş ücreti"), lang("Friendly guide", "Dost rehber"),
            lang("Storm shelter", "Fırtına barınağı"), lang("Lost supplies", "Kaybolan erzak"),
            lang("Wolf pass", "Kurt geçidi"), lang("Roadside discovery", "Yol üstü keşif"),
            lang("Traveling alchemist", "Gezgin simyacı"), lang("Wrecked wagon", "Devrilmiş araba"),
            lang("Bridge toll", "Köprü geçişi"), lang("Roadside thief", "Yol hırsızı"),
            lang("Werewolf", "Kurt adam"), lang("Night vampires", "Gece vampirleri"),
            lang("Civil War skirmish", "İç Savaş çatışması"), lang("Hidden purse", "Gizli kese"),
            lang("Kind traveler", "Yardımsever yolcu"), lang("Rescue caravan", "Kervanı kurtar"),
            lang("Thalmor patrol", "Thalmor devriyesi"), lang("Necromancer ritual", "Necromancer ayini"),
            lang("Beast ambush", "Yırtıcı pususu"), lang("Dragon ambush", "Ejderha saldırısı"),
            lang("Skooma smuggler", "Kaçakçı"), lang("Stray hound", "Kayıp av köpeği"),
            lang("Traveling bard", "Gezgin ozan"), lang("Rescue family", "Aileyi kurtar"),
            lang("Safe journey", "Sorunsuz yolculuk"), lang("Travel failure", "Yolculuk başarısızlığı")
        };

        ImGuiMCP::TextDisabled(lang("Fast Travel Think Twice — World-Map Travel Fares, Risk & Roadside Quests",
                                    "Fast Travel Think Twice — Harita Seyahat Ücreti, Risk ve Yol Görevleri"));
        ImGuiMCP::Spacing();

        bool changed = false;
        if (ImGuiMCP::CollapsingHeader(lang("General Settings", "Genel Ayarlar"), ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGuiMCP::Spacing();
            changed |= ImGuiMCP::Combo(lang("Language", "Dil"), &g_config->language, languages, 2);
            changed |= ImGuiMCP::Checkbox(lang("Enable Fast Travel observation", "Hızlı seyahat gözlemini etkinleştir"), &g_config->enabled);
            changed |= ImGuiMCP::Checkbox(lang("Enable plugin logging", "Eklenti günlüğünü etkinleştir"), &g_config->loggingEnabled);
            if (g_config->loggingEnabled) {
                changed |= ImGuiMCP::Checkbox(lang("Debug logging", "Hata ayıklama günlüğü"), &g_config->debugLogging);
            }
            ImGuiMCP::Spacing();
        }

        if (ImGuiMCP::CollapsingHeader(lang("Travel Costs", "Seyahat Ücretleri"), ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGuiMCP::Spacing();
            changed |= ImGuiMCP::Checkbox(lang("Charge gold for map Fast Travel", "Harita seyahatinde altın al"), &g_config->travelCostsEnabled);
            if (g_config->travelCostsEnabled) {
                changed |= ImGuiMCP::SliderInt(lang("Base fare (gold)", "Taban ücret (altın)"), &g_config->baseTravelFare, 0, 500);
                changed |= ImGuiMCP::SliderInt(lang("Gold per 1,000 world units", "1.000 oyun birimi başına altın"), &g_config->goldPer1000WorldUnits, 0, 50);
                changed |= ImGuiMCP::SliderInt(lang("Event price increase per level (%)", "Seviye başına olay ücreti artışı (%)"), &g_config->eventPriceIncreasePerLevelPercent, 0, 10);
            }
            ImGuiMCP::Spacing();
        }

        if (g_config->travelCostsEnabled && ImGuiMCP::CollapsingHeader(lang("Travel Risk", "Seyahat Riski"), ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGuiMCP::Spacing();
            changed |= ImGuiMCP::Checkbox(lang("Show travel risk estimate", "Seyahat riski tahminini göster"), &g_config->riskPreviewEnabled);
            changed |= ImGuiMCP::SliderInt(lang("Base risk (%)", "Taban risk (%)"), &g_config->baseRiskPercent, 0, 100);
            changed |= ImGuiMCP::SliderInt(lang("Night risk modifier (%)", "Gece risk eklemesi (%)"), &g_config->nightRiskModifier, 0, 100);
            changed |= ImGuiMCP::SliderInt(lang("Rain/snow risk modifier (%)", "Yağmur/kar risk eklemesi (%)"), &g_config->weatherRiskModifier, 0, 100);
            changed |= ImGuiMCP::SliderInt(lang("Risk per 10,000 world units (%)", "10.000 oyun birimi başına risk (%)"), &g_config->riskPer10000WorldUnits, 0, 25);
            changed |= ImGuiMCP::SliderInt(lang("Maximum risk (%)", "En yüksek risk (%)"), &g_config->maximumRiskPercent, 0, 100);
            ImGuiMCP::Spacing();
        }

        if (g_config->travelCostsEnabled && ImGuiMCP::CollapsingHeader(lang("Travel Events & Test Mode", "Seyahat Olayları ve Test Modu"), ImGuiMCP::ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGuiMCP::Spacing();
            changed |= ImGuiMCP::Checkbox(lang("Enable risk-based road events", "Riske bağlı yol olaylarını etkinleştir"), &g_config->travelEventsEnabled);
            if (g_config->travelEventsEnabled) {
                changed |= ImGuiMCP::Checkbox(lang("Enable hostile NPC encounters", "Düşman NPC karşılaşmalarını etkinleştir"), &g_config->hostileEncountersEnabled);
                changed |= ImGuiMCP::SliderInt(lang("Resume prompt delay (sec)", "Devam penceresi gecikmesi (sn)"), &g_config->resumePromptDelaySeconds, 5, 60);
            }
            changed |= ImGuiMCP::Checkbox(lang("Force a selected event (test mode)", "Seçilen olayı zorla (test modu)"), &g_config->eventTestMode);
            if (g_config->eventTestMode) {
                changed |= ImGuiMCP::Combo(lang("Event to test", "Test edilecek olay"), &g_config->eventTestIndex, testEvents, 26);
                ImGuiMCP::TextWrapped(lang("Test mode forces the chosen event on every map trip.", "Test modu her harita seyahatinde seçilen olayı zorlar."));
            }
            ImGuiMCP::Spacing();
        }

        if (ImGuiMCP::CollapsingHeader(lang("Diagnostics", "Tanılama"))) {
            ImGuiMCP::Spacing();
            ImGuiMCP::Text(lang("Menu Framework API: %u", "Menu Framework API: %u"), g_apiVersion);
            const auto routeWaypointCount = FTTT::GetRouteWaypointCount();
            ImGuiMCP::Text(lang("Hidden route stops loaded: %u", "Yüklenen gizli ara durak: %u"), routeWaypointCount);
            if (FTTT::GetLastRouteMarkerPoolCount() > 0) {
                ImGuiMCP::Text(lang("Last route search: %d checked, %d stops found", "Son rota araması: %d incelendi, %d durak bulundu"),
                               FTTT::GetLastRouteMarkerPoolCount(), FTTT::GetLastRouteCandidateCount());
            }
            ImGuiMCP::Text(lang("Callbacks observed: %llu", "Gözlenen callback: %llu"), static_cast<unsigned long long>(FTTT::GetObservedCallbackCount()));
            ImGuiMCP::Text(lang("Last fare decision: %s", "Son ücret kararı: %s"), FTTT::GetLastCostDecision());
            if (FTTT::GetLastQuotedFare() > 0) {
                ImGuiMCP::Text(lang("Last quoted fare: %d gold", "Son ücret: %d altın"), FTTT::GetLastQuotedFare());
            }
            if (FTTT::GetLastEstimatedRisk() >= 0) {
                ImGuiMCP::Text(lang("Last estimated risk: %d%%", "Son tahmini risk: %%%d"), FTTT::GetLastEstimatedRisk());
            }
            if (FTTT::GetLastRoadEventRoll() >= 0) {
                ImGuiMCP::Text(lang("Last event roll: %d (%s)", "Son olay zarı: %d (%s)"), FTTT::GetLastRoadEventRoll(), FTTT::GetLastRoadEventName());
            }
            if (FTTT::GetLastEncounterSpawnCount() >= 0) {
                ImGuiMCP::Text(lang("Entities spawned: %d", "Oluşturulan varlık: %d"), FTTT::GetLastEncounterSpawnCount());
            }
            ImGuiMCP::Spacing();
        }

        if (ImGuiMCP::Button(lang("Reset to Defaults", "Varsayılan Ayarlara Dön"))) {
            *g_config = FTTT::Config{};
            changed = true;
        }
        ImGuiMCP::Spacing();

        if (changed) {
            SaveAndApply();
        }
    }
}

namespace FTTT::Menu
{
    bool Register(Config& a_config, std::filesystem::path a_configPath, SettingsChanged a_changed)
    {
        if (!::GetMenuFrameworkModule()) {
            return false;
        }

        using AddSectionItem = SKSEMenuFramework::Model::AddSectionItemFunction;
        if (!SKSEMenuFramework::Model::Internal::GetFunction<AddSectionItem>("AddSectionItem")) {
            return false;
        }

        g_config = &a_config;
        g_configPath = std::move(a_configPath);
        g_settingsChanged = a_changed;
        g_apiVersion = SKSEMenuFramework::GetMenuFrameworkAPIVersion();

        SKSEMenuFramework::SetSection("Fast Travel Think Twice");
        SKSEMenuFramework::AddSectionItem(FTTT::Localized(*g_config, "Settings", "Ayarlar"), RenderSettings);
        return true;
    }
}
