#pragma once

#include <cstdint>

#include "Config.h"

namespace FTTT
{
    [[nodiscard]] bool InstallMapTravelHook();
    void SetObserverEnabled(bool a_enabled) noexcept;
    [[nodiscard]] std::uint64_t GetObservedCallbackCount() noexcept;
    [[nodiscard]] std::uint32_t GetLastCallbackResult() noexcept;
    [[nodiscard]] std::int32_t GetLastFareDialogResult() noexcept;
    [[nodiscard]] const char* GetLastCostDecision() noexcept;
    [[nodiscard]] std::int32_t GetLastQuotedFare() noexcept;
    [[nodiscard]] std::int32_t GetLastEstimatedRisk() noexcept;
    [[nodiscard]] std::int32_t GetLastRoadEventRoll() noexcept;
    [[nodiscard]] bool WasLastRoadEventTriggered() noexcept;
    [[nodiscard]] const char* GetLastRoadEventName() noexcept;
    [[nodiscard]] std::int32_t GetLastEncounterSpawnCount() noexcept;
    [[nodiscard]] std::int32_t GetLastRouteMarkerPoolCount() noexcept;
    [[nodiscard]] std::int32_t GetLastRouteCandidateCount() noexcept;
    [[nodiscard]] std::uint32_t GetRouteWaypointCount() noexcept;
    void ResetPendingTravelEncounter() noexcept;
    void SetTravelCostConfig(const Config& a_config) noexcept;
}
