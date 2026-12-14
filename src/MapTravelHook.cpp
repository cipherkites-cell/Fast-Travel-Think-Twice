#include "MapTravelHook.h"
#include "RiskManager.h"
#include "Localization.h"

#include <RE/C/Calendar.h>
#include <RE/A/Actor.h>
#include <RE/P/ProcessLists.h>
#include <RE/B/BGSLocation.h>
#include <RE/F/FastTravelConfirmCallback.h>
#include <RE/E/ExtraMapMarker.h>
#include <RE/I/InterfaceStrings.h>
#include <RE/M/MessageBoxData.h>
#include <RE/B/BSTCreateFactoryManager.h>
#include <RE/M/MapMenu.h>
#include <RE/C/ContainerMenu.h>
#include <RE/U/UI.h>
#include <RE/M/Misc.h>
#include <RE/N/NavMesh.h>
#include <RE/S/Sky.h>
#include <RE/S/ScriptEventSourceHolder.h>
#include <RE/T/TES.h>
#include <RE/T/TESDataHandler.h>
#include <RE/T/TESCellAttachDetachEvent.h>
#include <RE/T/TESDeathEvent.h>
#include <RE/T/TESActivateEvent.h>
#include <RE/T/TESFastTravelEndEvent.h>
#include <RE/T/TESFurniture.h>
#include <RE/T/TESObjectCONT.h>
#include <RE/T/TESObjectSTAT.h>
#include <RE/T/TESQuest.h>
#include <RE/T/TESWeather.h>
#include <RE/T/TESWorldSpace.h>
#include <RE/S/SkyrimVM.h>
#include <RE/H/HandlePolicy.h>
#include <RE/F/FunctionArguments.h>
#include <RE/Offsets_VTABLE.h>
#include <REL/Relocation.h>

#include <atomic>
#include <array>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace
{
    using Message = RE::IMessageBoxCallback::Message;
    using RunFunction = void (*)(RE::FastTravelConfirmCallback*, Message);
    enum class CaravanState : std::int32_t
    {
        Inactive,
        TravelingToScene,
        NeedsHelp,
        Fighting,
        RewardReady,
        Recovering
    };

    RunFunction g_originalRun{};
    std::atomic_uint64_t g_requestId{ 1 };
    std::atomic_uint32_t g_lastCallbackResult{};
    std::atomic_int32_t g_lastFareDialogResult{ -1 };
    std::atomic_bool g_observerEnabled{ true };
    enum class CostDecision : std::uint32_t
    {
        NotChecked,
        CostsDisabled,
        InvalidCallback,
        NoDestination,
        UnsupportedReference,
        WorldspaceMismatch,
        InsufficientGold,
        ConfirmationOpened,
        ConfirmationUnavailable,
        Cancelled,
        PaymentFailed,
        FarePaid
    };
    std::atomic<CostDecision> g_lastCostDecision{ CostDecision::NotChecked };
    std::atomic_int32_t g_lastQuotedFare{};
    std::atomic_int32_t g_lastEstimatedRisk{ -1 };
    std::atomic_int32_t g_lastRoadEventRoll{ -1 };
    std::atomic_bool g_lastRoadEventTriggered{};
    std::atomic_int32_t g_lastRoadEventType{ -1 };
    std::atomic_int32_t g_pendingSpawnEncounter{};
    std::atomic_int32_t g_pendingArrivalEvent{ -1 };
    std::atomic<CaravanState> g_caravanState{ CaravanState::Inactive };
    std::atomic_bool g_caravanDialogOpen{};
    std::atomic_bool g_caravanWaitingForRecoveryArrival{};
    std::atomic_int64_t g_pendingSpawnDeadlineMs{};
    std::atomic_int32_t g_lastEncounterSpawnCount{ -1 };
    std::atomic_int32_t g_lastRouteMarkerPoolCount{};
    std::atomic_int32_t g_lastRouteCandidateCount{};
    std::vector<RE::ObjectRefHandle> g_activeEncounterRefs;
    std::vector<RE::ObjectRefHandle> g_thiefEncounterRefs;
    std::vector<RE::ObjectRefHandle> g_caravanBanditRefs;
    std::vector<RE::ObjectRefHandle> g_questEnemyRefs;
    std::vector<RE::ObjectRefHandle> g_routeWaypointRefs;
    std::vector<RE::FormID> g_recentRouteStopIDs;
    std::atomic<RE::FormID> g_activeCombatQuestFormID{ 0 };
    std::atomic<RE::FormID> g_pendingArrivalQuestFormID{ 0 };
    std::atomic<RE::FormID> g_lockedDestinationFormID{ 0 };
    std::atomic_int32_t g_lockedRoadEvent{ -1 };
    RE::ObjectRefHandle g_caravanLeader{};
    RE::ObjectRefHandle g_caravanGuard{};
    RE::ObjectRefHandle g_alchemistNPC{};
    RE::ObjectRefHandle g_guideNPC{};
    RE::ObjectRefHandle g_travelerNPC{};
    RE::ObjectRefHandle g_smugglerNPC{};
    RE::ObjectRefHandle g_houndNPC{};
    RE::ObjectRefHandle g_bardNPC{};
    RE::ObjectRefHandle g_shelterKeeperNPC{};
    std::atomic_bool g_alchemistDialogOpen{};
    std::atomic_bool g_smugglerDialogOpen{};
    std::atomic_bool g_bardDialogOpen{};
    std::atomic_bool g_shelterDialogOpen{};
    RE::ObjectRefHandle g_caravanDestination{};
    RE::ObjectRefHandle g_caravanMidpoint{};
    RE::BSTSmartPointer<RE::FastTravelConfirmCallback> g_caravanTravelCallback{};
    RE::ObjectRefHandle g_resumeDestination{};
    RE::BSTSmartPointer<RE::FastTravelConfirmCallback> g_resumeTravelCallback{};
    std::atomic_bool g_resumeDialogOpen{};
    std::atomic_bool g_waitingForChestClose{};
    FTTT::Config g_travelCostConfig{};

    RE::TESQuest* GetRoadThiefQuest()
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        return handler ? handler->LookupForm<RE::TESQuest>(0x00000800u, "FastTravelThinkTwice.esp") : nullptr;
    }

    RE::TESQuest* GetCaravanRescueQuest()
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        return handler ? handler->LookupForm<RE::TESQuest>(0x00000801u, "FastTravelThinkTwice.esp") : nullptr;
    }

    bool CallQuestFunction(RE::TESQuest* a_quest, const char* a_function, RE::BSScript::IFunctionArguments* a_arguments)
    {
        auto* vm = RE::SkyrimVM::GetSingleton();
        if (!vm || !vm->impl || !a_quest) {
            logger::warn("Could not resolve quest or Papyrus VM for {}.", a_function);
            return false;
        }
        RE::VMTypeID questType{};
        if (!vm->impl->GetTypeIDForScriptObject(RE::BSFixedString("Quest"), questType)) {
            logger::warn("Could not resolve the Papyrus Quest type for {}.", a_function);
            return false;
        }
        auto* handlePolicy = vm->impl->GetObjectHandlePolicy();
        const auto handle = handlePolicy ? handlePolicy->GetHandleForObject(questType, a_quest) : 0;
        if (handle == 0) {
            logger::warn("Could not create a Papyrus handle for quest {}.", a_quest->GetFormID());
            return false;
        }
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> result;
        const auto dispatched = vm->impl->DispatchMethodCall(
            handle, RE::BSFixedString("Quest"), RE::BSFixedString(a_function), a_arguments, result);
        return dispatched;
    }

    void ApplyNativeObjectiveState(RE::TESQuest* a_quest, std::uint16_t a_index, bool a_displayed, bool a_completed)
    {
        if (!a_quest) {
            return;
        }
        for (auto* obj : a_quest->objectives) {
            if (!obj || obj->index != a_index) {
                continue;
            }
            if (a_completed) {
                obj->state = a_displayed ? RE::QUEST_OBJECTIVE_STATE::kCompletedDisplayed : RE::QUEST_OBJECTIVE_STATE::kCompleted;
            } else {
                obj->state = a_displayed ? RE::QUEST_OBJECTIVE_STATE::kDisplayed : RE::QUEST_OBJECTIVE_STATE::kDormant;
            }
        }
    }

    void ApplyNativeStage(RE::TESQuest* a_quest, std::uint32_t a_stage, bool a_completeQuest = false)
    {
        if (!a_quest) {
            return;
        }
        a_quest->currentStage = static_cast<std::uint16_t>(a_stage);
        if (a_completeQuest) {
            a_quest->data.flags.set(RE::QuestFlag::kCompleted);
        }
    }

    bool CallRoadThiefQuestFunction(const char* a_function, RE::BSScript::IFunctionArguments* a_arguments)
    {
        auto* quest = GetRoadThiefQuest();
        if (!quest) {
            logger::warn("Roadside thief mini-quest plugin is missing for {}.", a_function);
            return false;
        }
        return CallQuestFunction(quest, a_function, a_arguments);
    }

    void SetRoadThiefQuestStage(std::uint32_t a_stage)
    {
        auto* quest = GetRoadThiefQuest();
        if (!quest) {
            logger::warn("Roadside thief mini-quest plugin is missing or its quest record is unavailable.");
            return;
        }
        if (a_stage == 10 && quest->IsCompleted()) {
            quest->ResetAndUpdate();
        }
        if (!quest->IsRunning() && !quest->Start()) {
            logger::warn("Could not start the roadside thief mini-quest.");
            return;
        }
        if (!CallRoadThiefQuestFunction("SetStage", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_stage)))) {
            ApplyNativeStage(quest, a_stage, a_stage >= 30);
        }
        if (a_stage == 40 || a_stage == 50) {
            if (!CallRoadThiefQuestFunction("SetObjectiveCompleted", RE::MakeFunctionArguments(std::int32_t{ 20 }, true))) {
                ApplyNativeObjectiveState(quest, 20, false, true);
            }
        }
    }

    void SetRoadThiefObjective(std::uint32_t a_objective, bool a_displayed, bool a_completed = false)
    {
        if (!CallRoadThiefQuestFunction("SetObjectiveDisplayed", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_objective), bool{ a_displayed }))) {
            ApplyNativeObjectiveState(GetRoadThiefQuest(), static_cast<std::uint16_t>(a_objective), a_displayed, a_completed);
            return;
        }
        if (a_completed) {
            CallRoadThiefQuestFunction("SetObjectiveCompleted", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_objective), true));
        }
    }

    void SetCaravanRescueQuestStage(std::uint32_t a_stage)
    {
        auto* quest = GetCaravanRescueQuest();
        if (!quest) {
            logger::error("Caravan rescue quest record 000801 is missing from FastTravelThinkTwice.esp.");
            return;
        }
        if (a_stage == 10 && quest->IsCompleted()) {
            quest->ResetAndUpdate();
        }
        if (!quest->IsRunning() && !quest->Start()) {
            logger::error("Could not start caravan rescue quest at stage {}.", a_stage);
            return;
        }
        if (!CallQuestFunction(quest, "SetStage", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_stage)))) {
            ApplyNativeStage(quest, a_stage, a_stage >= 40);
        }

        const auto objective = [&](std::int32_t a_id, bool a_display, bool a_complete = false) {
            if (!CallQuestFunction(quest, "SetObjectiveDisplayed", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_id), bool{ a_display }))) {
                ApplyNativeObjectiveState(quest, static_cast<std::uint16_t>(a_id), a_display, a_complete);
                return;
            }
            if (a_complete) {
                CallQuestFunction(quest, "SetObjectiveCompleted", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_id), true));
            }
        };
        switch (a_stage) {
        case 10:
            objective(10, true);
            break;
        case 20:
            objective(10, false, true);
            objective(20, true);
            break;
        case 30:
            objective(20, false, true);
            objective(30, true);
            break;
        case 40:
            objective(30, false, true);
            break;
        case 50:
            objective(10, false);
            objective(20, false);
            objective(30, false);
            break;
        default:
            break;
        }
        logger::info("Caravan rescue quest advanced to stage {}.", a_stage);
    }

    RE::TESQuest* GetEventQuest(RE::FormID a_localFormID)
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        return handler && a_localFormID != 0 ? handler->LookupForm<RE::TESQuest>(a_localFormID, "FastTravelThinkTwice.esp") : nullptr;
    }

    void SetEventQuestStage(RE::FormID a_localFormID, std::uint32_t a_stage, std::int32_t a_completeObj = -1, std::int32_t a_displayObj = -1)
    {
        auto* quest = GetEventQuest(a_localFormID);
        if (!quest) {
            return;
        }
        if (a_stage == 10 && quest->IsCompleted()) {
            quest->ResetAndUpdate();
        }
        if (!quest->IsRunning() && !quest->Start()) {
            logger::warn("Could not start event quest {:08X} at stage {}.", a_localFormID, a_stage);
            return;
        }
        if (!CallQuestFunction(quest, "SetStage", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_stage)))) {
            ApplyNativeStage(quest, a_stage, a_stage >= 20 && a_localFormID != 0x802u && a_localFormID != 0x803u && a_localFormID != 0x804u && a_localFormID != 0x805u && a_localFormID != 0x806u && a_localFormID != 0x80Du && a_localFormID != 0x811u && a_localFormID != 0x812u && a_localFormID != 0x813u && a_localFormID != 0x814u ? true : a_stage >= 30);
        }
        if (a_completeObj >= 0) {
            if (!CallQuestFunction(quest, "SetObjectiveDisplayed", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_completeObj), false))) {
                ApplyNativeObjectiveState(quest, static_cast<std::uint16_t>(a_completeObj), false, true);
            } else {
                CallQuestFunction(quest, "SetObjectiveCompleted", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_completeObj), true));
            }
        }
        if (a_displayObj >= 0) {
            if (!CallQuestFunction(quest, "SetObjectiveDisplayed", RE::MakeFunctionArguments(static_cast<std::int32_t>(a_displayObj), true))) {
                ApplyNativeObjectiveState(quest, static_cast<std::uint16_t>(a_displayObj), true, false);
            }
        }
    }

    void SetCostDecision(CostDecision a_decision) noexcept
    {
        g_lastCostDecision.store(a_decision, std::memory_order_relaxed);
    }

    void ContinueVanillaTravel(RE::BSTSmartPointer<RE::FastTravelConfirmCallback> a_callback, Message a_message,
                               RE::ObjectRefHandle a_checkpoint = {})
    {
        if (!a_callback || !g_originalRun) {
            return;
        }

        const auto runOriginal = [a_message, a_checkpoint](RE::FastTravelConfirmCallback* a_callback) {
            if (!a_callback || !g_originalRun) {
                return;
            }
            if (a_checkpoint && a_callback->mapMenu) {
                a_callback->mapMenu->GetRuntimeData().mapMarker = a_checkpoint;
                if (auto markerRef = a_checkpoint.get(); markerRef) {
                    if (auto* marker = markerRef.get()) {
                        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                            auto& discoveredMarkers = player->GetPlayerRuntimeData().currentMapMarkers;
                            const auto alreadyRegistered = std::any_of(discoveredMarkers.begin(), discoveredMarkers.end(), [marker](const auto& handle) {
                                auto existingReference = handle.get();
                                auto* existing = existingReference.get();
                                return existing && existing->GetFormID() == marker->GetFormID();
                            });
                            if (!alreadyRegistered) {
                                discoveredMarkers.push_back(a_checkpoint);
                            }
                        }
                        logger::info("Applying route stop marker {:08X} immediately before vanilla travel confirmation.", marker->GetFormID());
                    }
                }
            }
            g_originalRun(a_callback, a_message);
        };

        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([callback = std::move(a_callback), runOriginal]() mutable {
                runOriginal(callback.get());
            });
        } else {
            runOriginal(a_callback.get());
        }
    }

    struct TravelQuote
    {
        double distance{};
        std::int32_t cost{};
        std::int32_t riskPercent{};
        bool distanceKnown{ true };
        std::string destination;
    };

    std::string GetMapMarkerName(RE::TESObjectREFR* a_target)
    {
        if (!a_target) {
            return "selected location";
        }

        const auto* extraMarker = a_target->extraList.GetByType<RE::ExtraMapMarker>();
        if (!extraMarker || !extraMarker->mapData) {
            return "selected location";
        }

        const auto* name = extraMarker->mapData->locationName.fullName.data();
        if (!name || name[0] == '\0') {
            return "selected location";
        }

        std::string result(name);
        constexpr std::size_t maxMapMarkerNameLength = 128;
        if (result.size() > maxMapMarkerNameLength) {
            result.resize(maxMapMarkerNameLength);
        }
        return result;
    }

    bool GetTamrielPosition(RE::TESObjectREFR* a_ref, RE::NiPoint3& a_outPos) noexcept
    {
        if (!a_ref) {
            return false;
        }
        auto* ws = a_ref->GetWorldspace();
        if (!ws) {
            return false;
        }
        constexpr RE::FormID tamrielFormID = 0x0000003Cu;
        if (ws->GetFormID() == tamrielFormID) {
            a_outPos = a_ref->GetPosition();
            return true;
        }
        if (ws->parentWorld && ws->parentWorld->GetFormID() == tamrielFormID) {
            const auto pos = a_ref->GetPosition();
            const auto scale = ws->worldMapOffsetData.mapScale > 0.0f ? ws->worldMapOffsetData.mapScale : 1.0f;
            a_outPos = {
                pos.x * scale + ws->worldMapOffsetData.mapOffsetX,
                pos.y * scale + ws->worldMapOffsetData.mapOffsetY,
                pos.z + ws->worldMapOffsetData.mapOffsetZ
            };
            return true;
        }
        return false;
    }

    std::optional<TravelQuote> MakeQuote(RE::FastTravelConfirmCallback* a_callback)
    {
        if (!a_callback || !a_callback->mapMenu) {
            SetCostDecision(CostDecision::InvalidCallback);
            return std::nullopt;
        }

        const auto markerHandle = a_callback->mapMenu->GetRuntimeData().mapMarker;
        auto target = markerHandle.get();
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!target || !player) {
            SetCostDecision(CostDecision::NoDestination);
            return std::nullopt;
        }

        auto* playerCell = player->GetParentCell();
        auto* playerWorldspace = player->GetWorldspace();
        auto* targetWorldspace = target->GetWorldspace();
        RE::NiPoint3 from{};
        RE::NiPoint3 to{};
        const auto bothInTamriel = GetTamrielPosition(player, from) && GetTamrielPosition(target.get(), to);
        const auto distanceKnown = bothInTamriel || (targetWorldspace && playerWorldspace && targetWorldspace == playerWorldspace);
        if (!distanceKnown) {
            logger::info("Fast Travel distance unavailable for this request (target worldspace={}, player worldspace={}); using base fare.",
                         targetWorldspace ? targetWorldspace->GetFormID() : 0,
                         playerWorldspace ? playerWorldspace->GetFormID() : 0);
        }

        double distance = 0.0;
        if (distanceKnown) {
            if (!bothInTamriel) {
                from = player->GetPosition();
                to = target->GetPosition();
            }
            const auto dx = static_cast<double>(to.x) - from.x;
            const auto dy = static_cast<double>(to.y) - from.y;
            distance = std::hypot(dx, dy);
            if (!std::isfinite(distance)) {
                distance = 0.0;
            }
        }
        const auto distanceUnits = static_cast<std::int64_t>(std::ceil(distance));
        const auto distanceBlocks = static_cast<std::int64_t>(std::ceil(distance / 1000.0));
        const auto rawCost = static_cast<std::int64_t>(g_travelCostConfig.baseTravelFare) +
                             distanceBlocks * g_travelCostConfig.goldPer1000WorldUnits;
        const auto cost = static_cast<std::int32_t>((std::min<std::int64_t>)(rawCost, (std::numeric_limits<std::int32_t>::max)()));
        g_lastQuotedFare.store(cost, std::memory_order_relaxed);

        const auto* calendar = RE::Calendar::GetSingleton();
        const auto hour = calendar ? calendar->GetHour() : 12.0f;
        const auto night = hour >= 20.0f || hour < 6.0f;
        const auto* sky = RE::Sky::GetSingleton();
        const auto adverseWeather = sky && playerCell && !playerCell->IsInteriorCell() && (sky->IsRaining() || sky->IsSnowing());
        auto risk = FTTT::CalculateRisk(g_travelCostConfig,
                                        FTTT::RiskContext{ distance, night, adverseWeather });
        std::int32_t followers{};
        if (auto* procLists = RE::ProcessLists::GetSingleton()) {
            for (const auto& handle : procLists->highActorHandles) {
                auto actorPtr = handle.get();
                if (auto* actor = actorPtr.get(); actor && actor->IsPlayerTeammate() && !actor->IsDead()) {
                    ++followers;
                    if (followers >= 3) break;
                }
            }
        }
        if (followers > 0) {
            risk.riskPercent = (std::max)(0, risk.riskPercent - followers * 5);
        }
        g_lastEstimatedRisk.store(g_travelCostConfig.riskPreviewEnabled ? risk.riskPercent : -1, std::memory_order_relaxed);

        SetCostDecision(CostDecision::ConfirmationOpened);
        return TravelQuote{ static_cast<double>(distanceUnits), cost, risk.riskPercent, distanceKnown, GetMapMarkerName(target.get()) };
    }

    enum class RoadEvent : std::int32_t
    {
        BanditToll,
        FriendlyGuide,
        StormShelter,
        LostSupplies,
        WolfEscort,
        ExploreSite,
        TravelingMerchant,
        WreckedWagon,
        StolenPurse,
        RoadThief,
        WerewolfHunt,
        NightVampireAttack,
        CivilWarRemnants,
        HiddenCache,
        KindTraveler,
        RescueCaravan,
        ThalmorPatrol,
        NecromancerRitual,
        BeastAmbush,
        DragonAmbush,
        SkoomaSmuggler,
        StrayHound,
        TravelingBard,
        RescueFamily,
        SafeJourney,
        TravelFailure,
        Count
    };

    enum class SpawnEncounter : std::int32_t
    {
        None,
        Wolves,
        Bandits,
        Werewolf,
        Vampires,
        Thief,
        CivilWar,
        CaravanSurvivors,
        Alchemist,
        WagonCache,
        DiscoveryChest,
        ShelterCamp,
        LostBag,
        BridgeThief,
        FriendlyGuideNPC,
        HiddenCacheChest,
        KindTravelerNPC,
        Thalmor,
        Necromancers,
        FrostTroll,
        SabreCat,
        Dragon,
        SmugglerNPC,
        HoundAndChest,
        BardNPC,
        FamilyAndBandits
    };

    void RegisterRouteWaypoints()
    {
        g_routeWaypointRefs.clear();
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler) {
            return;
        }

        constexpr std::uint32_t firstLocalFormID = 0x800;
        constexpr std::uint32_t maximumRouteWaypoints = 0x100000;
        for (std::uint32_t index = 0; index < maximumRouteWaypoints; ++index) {
            auto* waypoint = handler->LookupForm<RE::TESObjectREFR>(firstLocalFormID + index, "FastTravelThinkTwiceWaypoints.esp");
            if (!waypoint) {
                if (index == 0) {
                    logger::warn("Hidden route waypoints were not found. Enable FastTravelThinkTwiceWaypoints.esp to use road-side encounter stops.");
                }
                break;
            }
            g_routeWaypointRefs.push_back(waypoint->GetHandle());
        }
        logger::info("Registered {} hidden route waypoints from FastTravelThinkTwiceWaypoints.esp.", g_routeWaypointRefs.size());
    }

    bool IsSafeRoadsideTestStop(RE::MARKER_TYPE a_type) noexcept;

    bool IsSuitableRouteMarker(RoadEvent a_event, RE::MARKER_TYPE a_type) noexcept
    {
        switch (a_event) {
        case RoadEvent::RescueCaravan:
            // Roadside camp/farm/woodland/shelter markers are preferred, but
            // any non-settlement, non-dungeon outdoor marker is a valid caravan
            // rescue fallback when the player's route has no preferred marker.
            return IsSafeRoadsideTestStop(a_type);
        case RoadEvent::RoadThief:
            return a_type == RE::MARKER_TYPE::kShack || a_type == RE::MARKER_TYPE::kFarm ||
                   a_type == RE::MARKER_TYPE::kWoodMill || a_type == RE::MARKER_TYPE::kStable ||
                   a_type == RE::MARKER_TYPE::kClearing || a_type == RE::MARKER_TYPE::kPass ||
                   a_type == RE::MARKER_TYPE::kLandmark;
        case RoadEvent::CivilWarRemnants:
            return a_type == RE::MARKER_TYPE::kImperialCamp || a_type == RE::MARKER_TYPE::kStormcloakCamp ||
                   a_type == RE::MARKER_TYPE::kFort || a_type == RE::MARKER_TYPE::kClearing ||
                   a_type == RE::MARKER_TYPE::kPass || a_type == RE::MARKER_TYPE::kLandmark;
        case RoadEvent::TravelFailure:
            return a_type == RE::MARKER_TYPE::kPass || a_type == RE::MARKER_TYPE::kClearing ||
                   a_type == RE::MARKER_TYPE::kLandmark || a_type == RE::MARKER_TYPE::kFort;
        case RoadEvent::BanditToll:
        case RoadEvent::WolfEscort:
        case RoadEvent::WerewolfHunt:
        case RoadEvent::NightVampireAttack:
        case RoadEvent::ThalmorPatrol:
        case RoadEvent::NecromancerRitual:
        case RoadEvent::BeastAmbush:
        case RoadEvent::DragonAmbush:
        case RoadEvent::RescueFamily:
            return a_type == RE::MARKER_TYPE::kCamp || a_type == RE::MARKER_TYPE::kFort ||
                   a_type == RE::MARKER_TYPE::kGiantCamp || a_type == RE::MARKER_TYPE::kPass ||
                   a_type == RE::MARKER_TYPE::kClearing || a_type == RE::MARKER_TYPE::kLandmark ||
                   a_type == RE::MARKER_TYPE::kShack;
        default:
            return a_type != RE::MARKER_TYPE::kCave && a_type != RE::MARKER_TYPE::kNordicRuin &&
                   a_type != RE::MARKER_TYPE::kDwemerRuin && a_type != RE::MARKER_TYPE::kShipwreck &&
                   a_type != RE::MARKER_TYPE::kMine && a_type != RE::MARKER_TYPE::kDragonLair;
        }
    }

    bool IsSafeRoadsideTestStop(RE::MARKER_TYPE a_type) noexcept
    {
        switch (a_type) {
        case RE::MARKER_TYPE::kCity:
        case RE::MARKER_TYPE::kTown:
        case RE::MARKER_TYPE::kSettlement:
        case RE::MARKER_TYPE::kCave:
        case RE::MARKER_TYPE::kNordicRuin:
        case RE::MARKER_TYPE::kDwemerRuin:
        case RE::MARKER_TYPE::kShipwreck:
        case RE::MARKER_TYPE::kDragonLair:
        case RE::MARKER_TYPE::kMine:
        case RE::MARKER_TYPE::kRiftenCastle:
        case RE::MARKER_TYPE::kRiftenCapitol:
        case RE::MARKER_TYPE::kWindhelmCastle:
        case RE::MARKER_TYPE::kWindhelmCapitol:
        case RE::MARKER_TYPE::kWhiterunCastle:
        case RE::MARKER_TYPE::kWhiterunCapitol:
        case RE::MARKER_TYPE::kSolitudeCastle:
        case RE::MARKER_TYPE::kSolitudeCapitol:
        case RE::MARKER_TYPE::kMarkarthCastle:
        case RE::MARKER_TYPE::kMarkarthCapitol:
        case RE::MARKER_TYPE::kWinterholdCastle:
        case RE::MARKER_TYPE::kWinterholdCapitol:
        case RE::MARKER_TYPE::kMorthalCastle:
        case RE::MARKER_TYPE::kMorthalCapitol:
        case RE::MARKER_TYPE::kFalkreathCastle:
        case RE::MARKER_TYPE::kFalkreathCapitol:
        case RE::MARKER_TYPE::kDawnstarCastle:
        case RE::MARKER_TYPE::kDawnstarCapitol:
        case RE::MARKER_TYPE::kDoor:
        case RE::MARKER_TYPE::kQuestTarget:
        case RE::MARKER_TYPE::kQuestTargetDoor:
        case RE::MARKER_TYPE::kPlayerSet:
        case RE::MARKER_TYPE::kYouAreHere:
        case RE::MARKER_TYPE::kFort:
        case RE::MARKER_TYPE::kCamp:
        case RE::MARKER_TYPE::kGiantCamp:
        case RE::MARKER_TYPE::kImperialCamp:
        case RE::MARKER_TYPE::kStormcloakCamp:
            return false;
        default:
            return true;
        }
    }

    // Select a unique discovered exterior marker whose marker type suits the
    // event. Dungeon and cave markers are never used for roadside encounters.
    RE::ObjectRefHandle FindMidRouteMarker(RE::FastTravelConfirmCallback* a_callback, RoadEvent a_event)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto targetReference = a_callback && a_callback->mapMenu ?
                                   a_callback->mapMenu->GetRuntimeData().mapMarker.get() : RE::NiPointer<RE::TESObjectREFR>{};
        auto* target = targetReference.get();
        if (!player || !target) {
            return {};
        }

        auto* targetWorldspace = target->GetWorldspace();
        auto* playerWorldspace = player->GetWorldspace();
        RE::NiPoint3 from{};
        RE::NiPoint3 to{};
        const auto bothInTamriel = GetTamrielPosition(player, from) && GetTamrielPosition(target, to);
        if (!bothInTamriel) {
            if (!targetWorldspace || !playerWorldspace || playerWorldspace != targetWorldspace) {
                logger::info("No midpoint marker: player and target do not share a valid worldspace (player={}, target={}).",
                             playerWorldspace ? playerWorldspace->GetFormID() : 0,
                             targetWorldspace ? targetWorldspace->GetFormID() : 0);
                return {};
            }
            from = player->GetPosition();
            to = target->GetPosition();
        }
        auto* routeWorldspace = bothInTamriel ? RE::TESForm::LookupByID<RE::TESWorldSpace>(0x0000003Cu) : targetWorldspace;
        if (!routeWorldspace) {
            return {};
        }

        const auto dx = static_cast<double>(to.x) - from.x;
        const auto dy = static_cast<double>(to.y) - from.y;
        const auto lengthSquared = dx * dx + dy * dy;
        if (lengthSquared < 2500.0 * 2500.0) {
            return {};
        }

        struct RouteCandidate
        {
            RE::ObjectRefHandle handle;
            double ratio;
            double crossTrack;
        };
        std::vector<RouteCandidate> candidates;
        std::unordered_set<RE::FormID> seen;
        g_lastRouteMarkerPoolCount.store(static_cast<std::int32_t>(g_routeWaypointRefs.size() + player->GetPlayerRuntimeData().currentMapMarkers.size()), std::memory_order_relaxed);
        g_lastRouteCandidateCount.store(0, std::memory_order_relaxed);
        const auto collectCandidates = [&](double a_maxCrossTrack, bool a_onlyCustomWaypoints) {
            candidates.clear();
            seen.clear();
            const auto considerWaypoint = [&](const RE::ObjectRefHandle& markerHandle, bool a_hiddenWaypoint) {
                auto markerReference = markerHandle.get();
                auto* marker = markerReference.get();
                if (!marker || marker == target) {
                    return;
                }
                auto* markerCell = marker->GetParentCell();
                auto* markerWorldspace = marker->GetWorldspace();
                if (a_hiddenWaypoint) {
                    if (markerWorldspace && markerWorldspace != routeWorldspace) {
                        return;
                    }
                    if (!markerWorldspace && routeWorldspace->GetFormID() != 0x0000003Cu) {
                        return;
                    }
                    if (markerCell && markerCell->IsInteriorCell()) {
                        return;
                    }
                } else {
                    if (!markerCell || markerCell->IsInteriorCell() || markerWorldspace != routeWorldspace) {
                        return;
                    }
                }
                const auto position = marker->GetPosition();
                if (markerCell) {
                    const auto waterHeight = markerCell->GetExteriorWaterHeight();
                    if (std::isfinite(waterHeight) && position.z < waterHeight + 32.0f) {
                        return;
                    }
                }
                if (!a_hiddenWaypoint) {
                    const auto* extraMarker = marker->extraList.GetByType<RE::ExtraMapMarker>();
                    if (!extraMarker || !extraMarker->mapData) {
                        return;
                    }
                    const auto markerType = extraMarker->mapData->type.get();
                    const auto eventSpecific = IsSuitableRouteMarker(a_event, markerType);
                    const auto caravanTestFallback = a_event == RoadEvent::RescueCaravan &&
                                                     g_travelCostConfig.eventTestMode &&
                                                     IsSafeRoadsideTestStop(markerType);
                    if (!eventSpecific && !caravanTestFallback) {
                        return;
                    }
                }
                if (!g_travelCostConfig.eventTestMode &&
                    std::find(g_recentRouteStopIDs.begin(), g_recentRouteStopIDs.end(), marker->GetFormID()) != g_recentRouteStopIDs.end()) {
                    return;
                }
                if (!seen.insert(marker->GetFormID()).second) {
                    return;
                }
                const auto mx = static_cast<double>(position.x) - from.x;
                const auto my = static_cast<double>(position.y) - from.y;
                const auto t = (mx * dx + my * dy) / lengthSquared;
                // Keep roadside interruptions away from the endpoints while
                // allowing broad map-marker spacing and winding modded routes.
                if (t < 0.10 || t > 0.90) {
                    return;
                }
                const auto crossTrack = std::abs(mx * dy - my * dx) / std::sqrt(lengthSquared);
                if (crossTrack > a_maxCrossTrack) {
                    return;
                }
                candidates.push_back({ markerHandle, t, crossTrack });
            };
            for (const auto& waypointHandle : g_routeWaypointRefs) {
                // The optional ESP deliberately uses invisible XMarker refs with
                // marker type None. They are valid exterior navmesh stops, but do
                // not carry ExtraMapMarker data like discovered vanilla markers.
                considerWaypoint(waypointHandle, true);
            }
            if (!a_onlyCustomWaypoints && candidates.empty()) {
                for (const auto& markerHandle : player->GetPlayerRuntimeData().currentMapMarkers) {
                    considerWaypoint(markerHandle, false);
                }
            }
        };
        collectCandidates(15000.0, true);
        if (candidates.empty()) {
            collectCandidates(25000.0, true);
        }
        if (candidates.empty()) {
            collectCandidates(35000.0, true);
        }
        if (candidates.empty()) {
            collectCandidates(25000.0, false);
        }
        g_lastRouteCandidateCount.store(static_cast<std::int32_t>(candidates.size()), std::memory_order_relaxed);

        if (!candidates.empty()) {
            static thread_local std::mt19937 randomEngine{ std::random_device{}() };
            std::uniform_int_distribution<std::size_t> pick(0, candidates.size() - 1);
            const auto& selected = candidates[pick(randomEngine)];
            if (auto markerReference = selected.handle.get(); markerReference) {
                auto* marker = markerReference.get();
            logger::info("Randomly selected event-specific route stop {} ({:08X}) at ratio {:.3f}, cross-track {:.0f}; target is {} ({:08X}).",
                             GetMapMarkerName(marker), marker->GetFormID(), selected.ratio, selected.crossTrack,
                             GetMapMarkerName(target), target->GetFormID());
            }
            return selected.handle;
        }

        logger::info("No unique exterior route stop found among {} markers for target {} ({:08X}), event {}.",
                     g_lastRouteMarkerPoolCount.load(std::memory_order_relaxed), GetMapMarkerName(target), target->GetFormID(), static_cast<std::int32_t>(a_event));
        return {};
    }

    const char* RoadEventName(RoadEvent a_event) noexcept
    {
        switch (a_event) {
        case RoadEvent::BanditToll: return FTTT::Localized(g_travelCostConfig, "Bandit toll", "Yol kesenler");
        case RoadEvent::FriendlyGuide: return FTTT::Localized(g_travelCostConfig, "Friendly guide", "Dost rehber");
        case RoadEvent::StormShelter: return FTTT::Localized(g_travelCostConfig, "Storm shelter", "FÄ±rtÄ±na barÄ±naÄŸÄ±");
        case RoadEvent::LostSupplies: return FTTT::Localized(g_travelCostConfig, "Lost supplies", "Kaybolan erzak");
        case RoadEvent::WolfEscort: return FTTT::Localized(g_travelCostConfig, "Wolf escort", "Kurt geÃ§idi rehberi");
        case RoadEvent::ExploreSite: return FTTT::Localized(g_travelCostConfig, "Roadside discovery", "Yol Ã¼stÃ¼ keÅŸif");
        case RoadEvent::TravelingMerchant: return FTTT::Localized(g_travelCostConfig, "Traveling merchant", "Gezgin tÃ¼ccar");
        case RoadEvent::WreckedWagon: return FTTT::Localized(g_travelCostConfig, "Wrecked wagon", "DevrilmiÅŸ araba");
        case RoadEvent::StolenPurse: return FTTT::Localized(g_travelCostConfig, "Stolen purse", "Ã‡alÄ±nan kese");
        case RoadEvent::RoadThief: return FTTT::Localized(g_travelCostConfig, "Roadside thief", "Yol hÄ±rsÄ±zÄ±");
        case RoadEvent::WerewolfHunt: return FTTT::Localized(g_travelCostConfig, "Werewolf on the road", "Yolda kurt adam");
        case RoadEvent::NightVampireAttack: return FTTT::Localized(g_travelCostConfig, "Night vampire attack", "Gece vampir saldÄ±rÄ±sÄ±");
        case RoadEvent::CivilWarRemnants: return FTTT::Localized(g_travelCostConfig, "Civil War skirmish", "Ä°Ã§ SavaÅŸ Ã§atÄ±ÅŸmasÄ±");
        case RoadEvent::HiddenCache: return FTTT::Localized(g_travelCostConfig, "Hidden cache", "Gizli erzak");
        case RoadEvent::KindTraveler: return FTTT::Localized(g_travelCostConfig, "Kind traveler", "YardÄ±msever yolcu");
        case RoadEvent::RescueCaravan: return FTTT::Localized(g_travelCostConfig, "Rescue the caravan", "KervanÄ± kurtar");
        case RoadEvent::ThalmorPatrol: return FTTT::Localized(g_travelCostConfig, "Thalmor patrol", "Thalmor devriyesi");
        case RoadEvent::NecromancerRitual: return FTTT::Localized(g_travelCostConfig, "Necromancer ritual", "Necromancer ayini");
        case RoadEvent::BeastAmbush: return FTTT::Localized(g_travelCostConfig, "Beast ambush", "YÄ±rtÄ±cÄ± pususu");
        case RoadEvent::DragonAmbush: return FTTT::Localized(g_travelCostConfig, "Dragon ambush", "Ejderha saldÄ±rÄ±sÄ±");
        case RoadEvent::SkoomaSmuggler: return FTTT::Localized(g_travelCostConfig, "Skooma smuggler", "KaÃ§akÃ§Ä±");
        case RoadEvent::StrayHound: return FTTT::Localized(g_travelCostConfig, "Stray hound", "KayÄ±p av kÃ¶peÄŸi");
        case RoadEvent::TravelingBard: return FTTT::Localized(g_travelCostConfig, "Traveling bard", "Gezgin ozan");
        case RoadEvent::RescueFamily: return FTTT::Localized(g_travelCostConfig, "Rescue family", "Aileyi kurtar");
        case RoadEvent::SafeJourney: return FTTT::Localized(g_travelCostConfig, "Safe journey", "Sorunsuz yolculuk");
        case RoadEvent::TravelFailure: return FTTT::Localized(g_travelCostConfig, "Journey diverted", "Yolculuk saptÄ±");
        case RoadEvent::Count: break;
        }
        return FTTT::Localized(g_travelCostConfig, "No event", "Olay yok");
    }

    std::int32_t EventPrice(std::int32_t a_basePrice) noexcept
    {
        const auto* player = RE::PlayerCharacter::GetSingleton();
        const auto level = player ? (std::max)(1, static_cast<std::int32_t>(player->GetLevel())) : 1;
        const auto increase = (std::clamp)(g_travelCostConfig.eventPriceIncreasePerLevelPercent, 0, 10);
        const auto percent = 100LL + static_cast<std::int64_t>(level - 1) * increase;
        const auto scaled = (static_cast<std::int64_t>((std::max)(0, a_basePrice)) * percent + 50) / 100;
        return static_cast<std::int32_t>((std::min<std::int64_t>)(scaled, 1000000));
    }

    std::string FormatPriceText(const char* a_english, const char* a_turkish, std::int32_t a_price)
    {
        return std::vformat(FTTT::Localized(g_travelCostConfig, a_english, a_turkish), std::make_format_args(a_price));
    }

    std::int64_t SteadyMilliseconds() noexcept
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }

    bool IsNightTime() noexcept
    {
        const auto* calendar = RE::Calendar::GetSingleton();
        const auto hour = calendar ? calendar->GetHour() : 12.0f;
        return hour >= 20.0f || hour < 6.0f;
    }

    std::int32_t GetPlayerSpeechLevel() noexcept
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* avo = player ? player->AsActorValueOwner() : nullptr;
        return avo ? static_cast<std::int32_t>(avo->GetActorValue(RE::ActorValue::kSpeech)) : 0;
    }

    bool IsPlayerHighElf() noexcept
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* race = player ? player->GetRace() : nullptr;
        return race && race->GetFormID() == 0x00013743u;
    }

    bool FindNearbyNavmeshPosition(RE::TESObjectCELL* a_cell,
                                   const RE::NiPoint3& a_candidate,
                                   float a_referenceZ,
                                   RE::NiPoint3& a_result)
    {
        auto* navMeshes = a_cell ? a_cell->GetRuntimeData().navMeshes : nullptr;
        if (!navMeshes) {
            return false;
        }

        bool found{};
        auto bestDelta = 128.0f;
        for (const auto& meshHandle : navMeshes->navMeshes) {
            auto* mesh = meshHandle.get();
            if (!mesh) {
                continue;
            }
            for (const auto& triangle : mesh->triangles) {
                if (triangle.triangleFlags.all(RE::BSNavmeshTriangle::TriangleFlag::kDeleted)) {
                    continue;
                }
                const auto i0 = triangle.vertices[0];
                const auto i1 = triangle.vertices[1];
                const auto i2 = triangle.vertices[2];
                if (i0 >= mesh->vertices.size() || i1 >= mesh->vertices.size() || i2 >= mesh->vertices.size()) {
                    continue;
                }
                const auto& p0 = mesh->vertices[i0].location;
                const auto& p1 = mesh->vertices[i1].location;
                const auto& p2 = mesh->vertices[i2].location;
                const auto denominator = (p1.y - p2.y) * (p0.x - p2.x) + (p2.x - p1.x) * (p0.y - p2.y);
                if (std::abs(denominator) < 0.001f) {
                    continue;
                }
                const auto u = ((p1.y - p2.y) * (a_candidate.x - p2.x) + (p2.x - p1.x) * (a_candidate.y - p2.y)) / denominator;
                const auto v = ((p2.y - p0.y) * (a_candidate.x - p2.x) + (p0.x - p2.x) * (a_candidate.y - p2.y)) / denominator;
                const auto w = 1.0f - u - v;
                if (u < 0.0f || v < 0.0f || w < 0.0f) {
                    continue;
                }
                const auto z = u * p0.z + v * p1.z + w * p2.z;
                const auto delta = std::abs(z - a_referenceZ);
                if (delta < bestDelta) {
                    bestDelta = delta;
                    a_result = RE::NiPoint3{ a_candidate.x, a_candidate.y, z + 4.0f };
                    found = true;
                }
            }
        }
        return found;
    }

    RE::NiPoint3 GroundedEncounterPosition(RE::TESObjectCELL* a_cell,
                                           const RE::NiPoint3& a_candidate,
                                           float a_referenceZ)
    {
        RE::NiPoint3 position{};
        if (FindNearbyNavmeshPosition(a_cell, a_candidate, a_referenceZ, position)) {
            return position;
        }
        auto* tes = RE::TES::GetSingleton();
        float groundHeight{};
        if (tes && tes->GetLandHeight(a_candidate, groundHeight)) {
            return { a_candidate.x, a_candidate.y, groundHeight + 8.0f };
        }
        return { a_candidate.x, a_candidate.y, a_referenceZ };
    }

    void SpawnCaravanWreckage(RE::PlayerCharacter* a_player,
                              RE::TESObjectCELL* a_cell,
                              const RE::NiPoint3& a_origin)
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!a_player || !a_cell || !handler) {
            return;
        }

        struct WreckPiece
        {
            RE::FormID baseFormID;
            RE::NiPoint3 offset;
            RE::NiPoint3 angle;
        };
        constexpr std::array pieces{
            WreckPiece{ 0x000C18E2u, { 220.0f, 40.0f, 0.0f }, { 0.0f, 1.45f, 0.4f } }, // VendorCartStatic01 (overturned)
            WreckPiece{ 0x000FE1F3u, { -120.0f, 95.0f, 0.0f }, { 0.0f, 0.0f, 0.3f } }, // HandCartCrate
            WreckPiece{ 0x000FE1F5u, { -170.0f, -70.0f, 0.0f }, { 1.4f, 0.0f, 0.0f } } // HandCartWheelL01
        };
        for (const auto& piece : pieces) {
            auto* base = handler->LookupForm<RE::TESObjectSTAT>(piece.baseFormID, "Skyrim.esm");
            if (!base) {
                logger::warn("Wreck piece {:08X} not found in Skyrim.esm.", piece.baseFormID);
                continue;
            }
            const RE::NiPoint3 candidate{ a_origin.x + piece.offset.x, a_origin.y + piece.offset.y, a_origin.z };
            const auto position = GroundedEncounterPosition(a_cell, candidate, a_origin.z);
            auto reference = a_player->PlaceObjectAtMe(base, false);
            if (!reference) {
                logger::warn("PlaceObjectAtMe failed for wreck piece {:08X}.", piece.baseFormID);
                continue;
            }
            reference->SetPosition(position);
            reference->data.angle = piece.angle;
            reference->Update3DPosition(true);
            g_activeEncounterRefs.push_back(reference->GetHandle());
        }
    }

    std::int32_t SpawnEncounterAtArrival(SpawnEncounter a_encounter)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!player || !cell || !handler || cell->IsInteriorCell() || player->IsInWater()) {
            g_lastEncounterSpawnCount.store(0, std::memory_order_relaxed);
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "No safe outdoor arrival point; no hostile encounter was spawned.",
                "GÃ¼venli bir dÄ±ÅŸ mekÃ¢n noktasÄ± bulunamadÄ±; dÃ¼ÅŸman karÅŸÄ±laÅŸmasÄ± oluÅŸturulmadÄ±."));
            return 0;
        }
        const bool isContainerOrPropEncounter =
            a_encounter == SpawnEncounter::WagonCache || a_encounter == SpawnEncounter::DiscoveryChest ||
            a_encounter == SpawnEncounter::ShelterCamp || a_encounter == SpawnEncounter::LostBag ||
            a_encounter == SpawnEncounter::HiddenCacheChest;
        const auto* navMeshes = cell->GetRuntimeData().navMeshes;
        if (!navMeshes || navMeshes->navMeshes.size() == 0) {
            if (a_encounter != SpawnEncounter::CaravanSurvivors && !isContainerOrPropEncounter) {
                g_lastEncounterSpawnCount.store(0, std::memory_order_relaxed);
                RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                    "This exterior cell has no loaded navmesh; encounter skipped.",
                    "Bu dÄ±ÅŸ hÃ¼crede yÃ¼klÃ¼ navmesh yok; karÅŸÄ±laÅŸma atlandÄ±."));
                return 0;
            }
            logger::warn("Encounter {} arrived in an exterior cell without navmesh; using grounded terrain placement fallback.",
                         static_cast<std::int32_t>(a_encounter));
        }

        const auto origin = player->GetPosition();
        if (isContainerOrPropEncounter) {
            if (a_encounter == SpawnEncounter::WagonCache) {
                SpawnCaravanWreckage(player, cell, origin);
            } else if (a_encounter == SpawnEncounter::ShelterCamp) {
                bool snowy = false;
                if (auto* loc = cell->GetLocation()) {
                    for (auto* cur = loc; cur && !snowy; cur = cur->parentLoc) {
                        if (const auto* raw = cur->GetFullName()) {
                            std::string locName{ raw };
                            std::transform(locName.begin(), locName.end(), locName.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                            snowy = locName.find("winterhold") != std::string::npos || locName.find("pale") != std::string::npos || locName.find("dawnstar") != std::string::npos;
                        }
                    }
                }
                if (auto* sky = RE::Sky::GetSingleton()) {
                    if (auto* storm = handler->LookupForm<RE::TESWeather>(snowy ? 0x000C8221u : 0x000C8220u, "Skyrim.esm")) {
                        sky->ForceWeather(storm, true);
                    }
                }
                if (auto* tentBase = handler->LookupForm<RE::TESObjectSTAT>(snowy ? 0x00085FE4u : 0x000800E2u, "Skyrim.esm")) {
                    if (auto tentRef = player->PlaceObjectAtMe(tentBase, false)) {
                        tentRef->SetPosition(GroundedEncounterPosition(cell, { origin.x + 220.0f, origin.y + 220.0f, origin.z }, origin.z));
                        tentRef->Update3DPosition(true);
                        g_activeEncounterRefs.push_back(tentRef->GetHandle());
                    }
                }
                if (auto* bedBase = handler->LookupForm<RE::TESFurniture>(0x00104B9Cu, "Skyrim.esm")) {
                    if (auto bedRef = player->PlaceObjectAtMe(bedBase, false)) {
                        bedRef->SetPosition(GroundedEncounterPosition(cell, { origin.x + 220.0f, origin.y + 150.0f, origin.z }, origin.z));
                        bedRef->Update3DPosition(true);
                        g_activeEncounterRefs.push_back(bedRef->GetHandle());
                    }
                }
                if (auto* crateBase = handler->LookupForm<RE::TESObjectSTAT>(0x000FE1F3u, "Skyrim.esm")) {
                    if (auto crateRef = player->PlaceObjectAtMe(crateBase, false)) {
                        crateRef->SetPosition(GroundedEncounterPosition(cell, { origin.x - 140.0f, origin.y + 110.0f, origin.z }, origin.z));
                        crateRef->Update3DPosition(true);
                        g_activeEncounterRefs.push_back(crateRef->GetHandle());
                    }
                }
                if (auto* keeperBase = handler->LookupForm<RE::TESNPC>(0x000B5D5Au, "Skyrim.esm")) {
                    if (auto keeperRef = player->PlaceObjectAtMe(keeperBase, false)) {
                        if (auto* keeper = keeperRef->As<RE::Actor>()) {
                            keeper->SetPosition(GroundedEncounterPosition(cell, { origin.x + 90.0f, origin.y - 80.0f, origin.z }, origin.z), true);
                            keeper->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Shelter Keeper", "BarÄ±nak BekÃ§isi")), true);
                            keeper->AllowPCDialogue(true);
                            g_shelterKeeperNPC = keeper->GetHandle();
                            g_activeEncounterRefs.push_back(keeper->GetHandle());
                        }
                    }
                }
            }
            if (auto* chestBase = handler->LookupForm<RE::TESObjectCONT>(0x0003AC21u, "Skyrim.esm")) {
                const auto chestPos = GroundedEncounterPosition(
                    cell,
                    a_encounter == SpawnEncounter::ShelterCamp
                        ? RE::NiPoint3{ origin.x - 140.0f, origin.y - 110.0f, origin.z }
                        : RE::NiPoint3{ origin.x + 120.0f, origin.y + 40.0f, origin.z },
                    origin.z);
                if (auto chestRef = player->PlaceObjectAtMe(chestBase, false)) {
                    chestRef->SetPosition(chestPos);
                    chestRef->Update3DPosition(true);
                    static thread_local std::mt19937 lootRng{ std::random_device{}() };
                    const auto addLoot = [&](RE::FormID a_formID, std::int32_t a_count) {
                        if (a_count <= 0) return;
                        if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(a_formID)) {
                            chestRef->AddObjectToContainer(obj, nullptr, a_count, nullptr);
                        }
                    };
                    if (a_encounter == SpawnEncounter::ShelterCamp) {
                        addLoot(0x000722BDu, 2); // Cooked Venison
                        addLoot(0x00065C97u, 2); // Bread
                        addLoot(0x00064B2Eu, 2); // Apple
                        addLoot(0x00034C5Du, 2); // Nord Mead
                        addLoot(0x0003AD74u, 1); // Wolf Pelt
                        addLoot(0x0003AD90u, 1); // Deer Hide
                        addLoot(0x0003AD52u, 1); // Bear Pelt
                    } else {
                        std::uniform_int_distribution<std::int32_t> goldDist(
                            a_encounter == SpawnEncounter::LostBag ? 15 : 25,
                            a_encounter == SpawnEncounter::HiddenCacheChest ? 60 : 85);
                        addLoot(0x0000000Fu, goldDist(lootRng));
                        addLoot(0x0003EADDu, 1); // Healing Potion
                        constexpr std::array extraPotions{ 0x0003EAE0u, 0x0003EAE5u };
                        std::uniform_int_distribution<std::size_t> potionPick(0, extraPotions.size() - 1);
                        addLoot(extraPotions[potionPick(lootRng)], 1);
                        if (a_encounter == SpawnEncounter::LostBag) {
                            addLoot(0x000722BDu, 1); // Cooked Venison
                            addLoot(0x00065C97u, 1); // Bread
                            addLoot(0x00064B2Eu, 2); // Apple
                        } else {
                            std::uniform_int_distribution<std::int32_t> lockpickDist(2, 5);
                            addLoot(0x0000000Au, lockpickDist(lootRng));
                            constexpr std::array miscPool{ 0x00063B46u, 0x00063B45u, 0x00063B42u, 0x0005ACE4u, 0x0002E4E3u };
                            std::uniform_int_distribution<std::size_t> miscPick(0, miscPool.size() - 1);
                            addLoot(miscPool[miscPick(lootRng)], 1);
                            addLoot(miscPool[miscPick(lootRng)], 1);
                        }
                    }
                    g_activeEncounterRefs.push_back(chestRef->GetHandle());
                    g_lastEncounterSpawnCount.store(1, std::memory_order_relaxed);
                    const auto* msg = FTTT::Localized(g_travelCostConfig,
                        a_encounter == SpawnEncounter::WagonCache ? "You found the wrecked wagon and a supply chest nearby." :
                        a_encounter == SpawnEncounter::ShelterCamp ? "You reached the roadside shelter camp and found supplies." :
                        a_encounter == SpawnEncounter::LostBag ? "You found your dropped supply chest nearby." :
                        a_encounter == SpawnEncounter::HiddenCacheChest ? "You found the hidden cache chest nearby." :
                        "You spotted a roadside chest nearby.",
                        a_encounter == SpawnEncounter::WagonCache ? "DevrilmiÅŸ arabayÄ± ve yakÄ±nÄ±nda bir erzak sandÄ±ÄŸÄ± buldun." :
                        a_encounter == SpawnEncounter::ShelterCamp ? "Yol Ã¼stÃ¼ barÄ±naÄŸÄ±na ulaÅŸtÄ±n ve erzak sandÄ±ÄŸÄ± buldun." :
                        a_encounter == SpawnEncounter::LostBag ? "DÃ¼ÅŸen erzak sandÄ±ÄŸÄ±nÄ± yakÄ±nda buldun." :
                        a_encounter == SpawnEncounter::HiddenCacheChest ? "Gizli zula sandÄ±ÄŸÄ±nÄ± yakÄ±nda buldun." :
                        "YakÄ±nda yol kenarÄ±nda bir sandÄ±k buldun.");
                    RE::DebugNotification(msg);
                    return 1;
                }
            }
            return 0;
        }
        RE::TESNPC* firstActorBase{};
        RE::TESNPC* secondActorBase{};
        RE::TESNPC* thirdActorBase{};
        std::int32_t wanted = 2;
        const bool isCaravanBandits = (a_encounter == SpawnEncounter::Bandits &&
                                       g_caravanState.load(std::memory_order_relaxed) == CaravanState::Fighting);
        switch (a_encounter) {
        case SpawnEncounter::Wolves:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00023ABEu, "Skyrim.esm");
            break;
        case SpawnEncounter::Bandits:
            if (isCaravanBandits) {
                firstActorBase = handler->LookupForm<RE::TESNPC>(0x0003DEEDu, "Skyrim.esm");  // Bandit Leader
                secondActorBase = handler->LookupForm<RE::TESNPC>(0x0009A549u, "Skyrim.esm"); // Bandit Archer
                thirdActorBase = handler->LookupForm<RE::TESNPC>(0x00039CF4u, "Skyrim.esm");  // Bandit Warrior
                wanted = 5;
            } else {
                firstActorBase = handler->LookupForm<RE::TESNPC>(0x00039CF4u, "Skyrim.esm");
            }
            break;
        case SpawnEncounter::Werewolf:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00023ABCu, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::Thief:
        case SpawnEncounter::BridgeThief:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00039CF4u, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::Vampires:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00032FE8u, "Skyrim.esm");  // EncVampire01Template
            secondActorBase = handler->LookupForm<RE::TESNPC>(0x00033424u, "Skyrim.esm"); // EncVampire01NordF
            wanted = 2;
            break;
        case SpawnEncounter::CivilWar:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00016942u, "Skyrim.esm");  // CWSoldierImperialNotGuard
            secondActorBase = handler->LookupForm<RE::TESNPC>(0x00016943u, "Skyrim.esm"); // CWSoldierSonsNotGuard
            wanted = 10;
            break;
        case SpawnEncounter::CaravanSurvivors:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x000BBCD2u, "Skyrim.esm");
            secondActorBase = handler->LookupForm<RE::TESNPC>(0x000B5D5Au, "Skyrim.esm");
            wanted = 3;
            break;
        case SpawnEncounter::Alchemist:
        case SpawnEncounter::FriendlyGuideNPC:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x000BBCD2u, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::KindTravelerNPC:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x000B5D5Au, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::Thalmor:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x0002B125u, "Skyrim.esm");  // Thalmor Justiciar
            secondActorBase = handler->LookupForm<RE::TESNPC>(0x0002B126u, "Skyrim.esm"); // Thalmor Soldier
            wanted = 3;
            break;
        case SpawnEncounter::Necromancers:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x001091ABu, "Skyrim.esm");  // Necromancer
            secondActorBase = handler->LookupForm<RE::TESNPC>(0x0002D1DEu, "Skyrim.esm"); // Skeleton
            wanted = 3;
            break;
        case SpawnEncounter::FrostTroll:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00106387u, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::SabreCat:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00023AB5u, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::Dragon:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x0001CA03u, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::SmugglerNPC:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x000BBCD2u, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::HoundAndChest:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x00109487u, "Skyrim.esm"); // WEFollowerDog
            wanted = 1;
            break;
        case SpawnEncounter::BardNPC:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x000B5D5Au, "Skyrim.esm");
            wanted = 1;
            break;
        case SpawnEncounter::FamilyAndBandits:
            firstActorBase = handler->LookupForm<RE::TESNPC>(0x0003DEEDu, "Skyrim.esm");  // Bandit Leader
            secondActorBase = handler->LookupForm<RE::TESNPC>(0x0009A549u, "Skyrim.esm"); // Bandit Archer
            thirdActorBase = handler->LookupForm<RE::TESNPC>(0x00039CF4u, "Skyrim.esm");  // Bandit Warrior
            wanted = 4;
            break;
        case SpawnEncounter::None:
        case SpawnEncounter::WagonCache:
        case SpawnEncounter::DiscoveryChest:
        case SpawnEncounter::ShelterCamp:
        case SpawnEncounter::LostBag:
        case SpawnEncounter::HiddenCacheChest:
            return 0;
        }
        if (!firstActorBase ||
            ((a_encounter == SpawnEncounter::CivilWar || a_encounter == SpawnEncounter::CaravanSurvivors ||
              a_encounter == SpawnEncounter::Vampires || a_encounter == SpawnEncounter::Thalmor ||
              a_encounter == SpawnEncounter::Necromancers) && !secondActorBase) ||
            (isCaravanBandits && (!secondActorBase || !thirdActorBase)) ||
            (a_encounter == SpawnEncounter::FamilyAndBandits && (!secondActorBase || !thirdActorBase))) {
            g_lastEncounterSpawnCount.store(0, std::memory_order_relaxed);
            logger::warn("Could not resolve the vanilla actor forms for encounter type {}.", static_cast<std::int32_t>(a_encounter));
            return 0;
        }

        if (a_encounter == SpawnEncounter::CaravanSurvivors) {
            SpawnCaravanWreckage(player, cell, origin);
        } else if (a_encounter == SpawnEncounter::FamilyAndBandits) {
            struct FamMember { RE::FormID id; RE::NiPoint3 off; const char* en; const char* tr; };
            constexpr std::array fam{
                FamMember{ 0x000BBCD2u, { 60.0f, 70.0f, 0.0f }, "Captive Father", "Esir Baba" },
                FamMember{ 0x000B5D5Au, { 95.0f, 55.0f, 0.0f }, "Captive Mother", "Esir Anne" },
                FamMember{ 0x000B94A3u, { 75.0f, 95.0f, 0.0f }, "Captive Child", "Esir Çocuk" }
            };
            for (std::size_t fi = 0; fi < fam.size(); ++fi) {
                if (auto* fBase = handler->LookupForm<RE::TESNPC>(fam[fi].id, "Skyrim.esm")) {
                    if (auto fRef = player->PlaceObjectAtMe(fBase, false)) {
                        if (auto* fActor = fRef->As<RE::Actor>()) {
                            fActor->SetPosition(GroundedEncounterPosition(cell, { origin.x + fam[fi].off.x, origin.y + fam[fi].off.y, origin.z }, origin.z), true);
                            fActor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, fam[fi].en, fam[fi].tr)), true);
                            g_activeEncounterRefs.push_back(fActor->GetHandle());
                        }
                    }
                }
            }
        } else if (a_encounter == SpawnEncounter::Necromancers) {
            if (auto* chestBase = handler->LookupForm<RE::TESObjectCONT>(0x0003AC21u, "Skyrim.esm")) {
                if (auto chestRef = player->PlaceObjectAtMe(chestBase, false); chestRef && chestRef->GetParentCell() == cell) {
                    chestRef->SetPosition(GroundedEncounterPosition(cell, { origin.x + 140.0f, origin.y + 80.0f, origin.z }, origin.z));
                    if (auto* sg = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0002E4E3u)) {
                        chestRef->AddObjectToContainer(sg, nullptr, 2, nullptr);
                    }
                    if (auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Fu)) {
                        chestRef->AddObjectToContainer(gold, nullptr, 35, nullptr);
                    }
                    g_activeEncounterRefs.push_back(chestRef->GetHandle());
                }
            }
        }
        constexpr std::array nearOffsets{
            RE::NiPoint3{ 0.0f, 0.0f, 0.0f },
            RE::NiPoint3{ 80.0f, 0.0f, 0.0f }, RE::NiPoint3{ -80.0f, 0.0f, 0.0f },
            RE::NiPoint3{ 0.0f, 80.0f, 0.0f }, RE::NiPoint3{ 0.0f, -80.0f, 0.0f },
            RE::NiPoint3{ 150.0f, 0.0f, 0.0f }, RE::NiPoint3{ -150.0f, 0.0f, 0.0f },
            RE::NiPoint3{ 0.0f, 150.0f, 0.0f }, RE::NiPoint3{ 0.0f, -150.0f, 0.0f },
            RE::NiPoint3{ 110.0f, 110.0f, 0.0f }, RE::NiPoint3{ -110.0f, 110.0f, 0.0f },
            RE::NiPoint3{ 110.0f, -110.0f, 0.0f }, RE::NiPoint3{ -110.0f, -110.0f, 0.0f }
        };
        constexpr std::array distantOffsets{
            RE::NiPoint3{ 720.0f, 0.0f, 0.0f }, RE::NiPoint3{ 780.0f, 160.0f, 0.0f },
            RE::NiPoint3{ 780.0f, -160.0f, 0.0f }, RE::NiPoint3{ 660.0f, 260.0f, 0.0f },
            RE::NiPoint3{ 660.0f, -260.0f, 0.0f }, RE::NiPoint3{ -720.0f, 0.0f, 0.0f },
            RE::NiPoint3{ -780.0f, 160.0f, 0.0f }, RE::NiPoint3{ -780.0f, -160.0f, 0.0f },
            RE::NiPoint3{ 0.0f, 750.0f, 0.0f }, RE::NiPoint3{ 0.0f, -750.0f, 0.0f }
        };
        constexpr std::array civilWarOffsets{
            RE::NiPoint3{ -320.0f, -160.0f, 0.0f }, RE::NiPoint3{ 320.0f, -160.0f, 0.0f },
            RE::NiPoint3{ -320.0f, -80.0f, 0.0f }, RE::NiPoint3{ 320.0f, -80.0f, 0.0f },
            RE::NiPoint3{ -320.0f, 0.0f, 0.0f }, RE::NiPoint3{ 320.0f, 0.0f, 0.0f },
            RE::NiPoint3{ -320.0f, 80.0f, 0.0f }, RE::NiPoint3{ 320.0f, 80.0f, 0.0f },
            RE::NiPoint3{ -320.0f, 160.0f, 0.0f }, RE::NiPoint3{ 320.0f, 160.0f, 0.0f },
            RE::NiPoint3{ -420.0f, 0.0f, 0.0f }, RE::NiPoint3{ 420.0f, 0.0f, 0.0f }
        };
        std::int32_t spawned{};
        std::optional<RE::NiPoint3> lastSafePosition;
        std::vector<RE::Actor*> spawnedImperials;
        std::vector<RE::Actor*> spawnedStormcloaks;
        const bool isDistantAmbush =
            isCaravanBandits || a_encounter == SpawnEncounter::FamilyAndBandits ||
            a_encounter == SpawnEncounter::Bandits || a_encounter == SpawnEncounter::Wolves ||
            a_encounter == SpawnEncounter::Werewolf || a_encounter == SpawnEncounter::Vampires ||
            a_encounter == SpawnEncounter::Thief || a_encounter == SpawnEncounter::BridgeThief ||
            a_encounter == SpawnEncounter::Thalmor || a_encounter == SpawnEncounter::Necromancers ||
            a_encounter == SpawnEncounter::FrostTroll || a_encounter == SpawnEncounter::SabreCat ||
            a_encounter == SpawnEncounter::Dragon;
        const auto& offsets = isDistantAmbush ? std::span<const RE::NiPoint3>(distantOffsets) :
                              a_encounter == SpawnEncounter::CivilWar ? std::span<const RE::NiPoint3>(civilWarOffsets) :
                              std::span<const RE::NiPoint3>(nearOffsets);
        for (const auto& offset : offsets) {
            const RE::NiPoint3 candidate{ origin.x + offset.x, origin.y + offset.y, origin.z };
            RE::NiPoint3 position{};
            if (!FindNearbyNavmeshPosition(cell, candidate, origin.z, position)) {
                if (a_encounter == SpawnEncounter::CaravanSurvivors || isDistantAmbush || a_encounter == SpawnEncounter::CivilWar) {
                    if (lastSafePosition) {
                        position = *lastSafePosition;
                    } else {
                        position = GroundedEncounterPosition(cell, candidate, origin.z);
                    }
                } else {
                    continue;
                }
            } else {
                lastSafePosition = position;
            }

            RE::TESNPC* actorBase = firstActorBase;
            if (isCaravanBandits || a_encounter == SpawnEncounter::FamilyAndBandits) {
                actorBase = spawned == 0 ? firstActorBase : (spawned <= 2 ? secondActorBase : thirdActorBase);
            } else if (a_encounter == SpawnEncounter::CaravanSurvivors) {
                actorBase = spawned == 0 ? firstActorBase : secondActorBase;
            } else if (a_encounter == SpawnEncounter::CivilWar || a_encounter == SpawnEncounter::Vampires) {
                actorBase = spawned % 2 == 1 ? secondActorBase : firstActorBase;
            } else if (a_encounter == SpawnEncounter::Thalmor || a_encounter == SpawnEncounter::Necromancers) {
                actorBase = spawned == 0 ? firstActorBase : secondActorBase;
            }
            auto reference = player->PlaceObjectAtMe(actorBase, false);
            auto* actor = reference ? reference->As<RE::Actor>() : nullptr;
            if (!actor || actor->GetParentCell() != cell) {
                if (reference) {
                    reference->SetDelete(true);
                }
                continue;
            }
            actor->SetPosition(position, true);
            if (a_encounter == SpawnEncounter::CivilWar) {
                if (spawned % 2 == 0) {
                    spawnedImperials.push_back(actor);
                } else {
                    spawnedStormcloaks.push_back(actor);
                }
            }
            if (a_encounter == SpawnEncounter::CaravanSurvivors) {
                const auto name = spawned == 0 ?
                    FTTT::Localized(g_travelCostConfig, "Wounded Caravan Leader", "YaralÄ± Kervan Lideri") :
                    FTTT::Localized(g_travelCostConfig, "Wounded Caravan Guard", "YaralÄ± Kervan MuhafÄ±zÄ±");
                actor->SetDisplayName(RE::BSFixedString(name), true);
                // The activation sink supplies the custom quest interaction;
                // the actor itself must still allow player activation.
                actor->AllowPCDialogue(true);
                if (spawned == 0) {
                    g_caravanLeader = actor->GetHandle();
                } else {
                    g_caravanGuard = actor->GetHandle();
                }
            } else if (a_encounter == SpawnEncounter::Alchemist) {
                actor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Traveling Alchemist", "Gezgin SimyacÄ±")), true);
                actor->AllowPCDialogue(true);
                g_alchemistNPC = actor->GetHandle();
            } else if (a_encounter == SpawnEncounter::FriendlyGuideNPC) {
                actor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Friendly Guide", "Dost Rehber")), true);
                actor->AllowPCDialogue(true);
                g_guideNPC = actor->GetHandle();
            } else if (a_encounter == SpawnEncounter::KindTravelerNPC) {
                actor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Kind Traveler", "YardÄ±msever Yolcu")), true);
                actor->AllowPCDialogue(true);
                g_travelerNPC = actor->GetHandle();
            } else if (a_encounter == SpawnEncounter::SmugglerNPC) {
                actor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Skooma Smuggler", "KaÃ§akÃ§Ä±")), true);
                actor->AllowPCDialogue(true);
                g_smugglerNPC = actor->GetHandle();
            } else if (a_encounter == SpawnEncounter::HoundAndChest) {
                actor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Stray Hound", "KayÄ±p Av KÃ¶peÄŸi")), true);
                actor->AllowPCDialogue(true);
                g_houndNPC = actor->GetHandle();
            } else if (a_encounter == SpawnEncounter::BardNPC) {
                actor->SetDisplayName(RE::BSFixedString(FTTT::Localized(g_travelCostConfig, "Traveling Bard", "Gezgin Ozan")), true);
                actor->AllowPCDialogue(true);
                g_bardNPC = actor->GetHandle();
            }
            g_activeEncounterRefs.push_back(actor->GetHandle());
            if (a_encounter == SpawnEncounter::Thief) {
                g_thiefEncounterRefs.push_back(actor->GetHandle());
            }
            if (a_encounter == SpawnEncounter::Bandits &&
                g_caravanState.load(std::memory_order_relaxed) == CaravanState::Fighting) {
                g_caravanBanditRefs.push_back(actor->GetHandle());
            } else if (a_encounter == SpawnEncounter::Bandits || a_encounter == SpawnEncounter::Wolves ||
                       a_encounter == SpawnEncounter::Werewolf || a_encounter == SpawnEncounter::Vampires ||
                       a_encounter == SpawnEncounter::CivilWar || a_encounter == SpawnEncounter::BridgeThief ||
                       a_encounter == SpawnEncounter::Thalmor || a_encounter == SpawnEncounter::Necromancers ||
                       a_encounter == SpawnEncounter::FrostTroll || a_encounter == SpawnEncounter::SabreCat ||
                       a_encounter == SpawnEncounter::Dragon || a_encounter == SpawnEncounter::FamilyAndBandits) {
                g_questEnemyRefs.push_back(actor->GetHandle());
            }
            ++spawned;
            if (spawned >= wanted) {
                break;
            }
        }

        if (a_encounter == SpawnEncounter::CivilWar && !spawnedImperials.empty() && !spawnedStormcloaks.empty()) {
            const auto pairs = (std::min)(spawnedImperials.size(), spawnedStormcloaks.size());
            for (std::size_t i = 0; i < pairs; ++i) {
                auto* imp = spawnedImperials[i];
                auto* storm = spawnedStormcloaks[i];
                if (imp && storm) {
                    storm->SetBeenAttacked(true);
                    imp->SetBeenAttacked(true);
                    storm->HandleHealthDamage(imp, 1.0f);
                    imp->HandleHealthDamage(storm, 1.0f);
                }
            }
            if (auto* vm = RE::SkyrimVM::GetSingleton(); vm && vm->impl) {
                RE::VMTypeID actorType{};
                if (vm->impl->GetTypeIDForScriptObject(RE::BSFixedString("Actor"), actorType)) {
                    auto* handlePolicy = vm->impl->GetObjectHandlePolicy();
                    const auto startFight = [&](RE::Actor* a_attacker, RE::Actor* a_target) {
                        if (!handlePolicy || !a_attacker || !a_target) return;
                        const auto handle = handlePolicy->GetHandleForObject(actorType, a_attacker);
                        if (handle == 0) return;
                        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> result;
                        vm->impl->DispatchMethodCall(handle, RE::BSFixedString("Actor"), RE::BSFixedString("StartCombat"),
                                                     RE::MakeFunctionArguments(static_cast<RE::Actor*>(a_target)), result);
                    };
                    for (std::size_t i = 0; i < pairs; ++i) {
                        startFight(spawnedImperials[i], spawnedStormcloaks[i]);
                        startFight(spawnedStormcloaks[i], spawnedImperials[i]);
                    }
                }
            }
        }
        g_lastEncounterSpawnCount.store(spawned, std::memory_order_relaxed);
        const RE::FormID combatQuestID =
            (a_encounter == SpawnEncounter::Bandits && g_caravanState.load(std::memory_order_relaxed) != CaravanState::Fighting) ? 0x802u :
            a_encounter == SpawnEncounter::Wolves ? 0x803u :
            a_encounter == SpawnEncounter::Werewolf ? 0x804u :
            a_encounter == SpawnEncounter::Vampires ? 0x805u :
            a_encounter == SpawnEncounter::CivilWar ? 0x806u :
            a_encounter == SpawnEncounter::BridgeThief ? 0x80Du :
            a_encounter == SpawnEncounter::Thalmor ? 0x811u :
            a_encounter == SpawnEncounter::Necromancers ? 0x812u :
            (a_encounter == SpawnEncounter::FrostTroll || a_encounter == SpawnEncounter::SabreCat) ? 0x813u :
            a_encounter == SpawnEncounter::Dragon ? 0x814u :
            a_encounter == SpawnEncounter::FamilyAndBandits ? 0x818u : 0u;
        if (combatQuestID != 0) {
            if (spawned > 0) {
                g_activeCombatQuestFormID.store(combatQuestID, std::memory_order_relaxed);
                SetEventQuestStage(combatQuestID, 20, 10, 20);
            } else {
                g_activeCombatQuestFormID.store(0, std::memory_order_relaxed);
                g_questEnemyRefs.clear();
                SetEventQuestStage(combatQuestID, 40, 10);
            }
        }
        if (a_encounter == SpawnEncounter::Thief && spawned > 0) {
            SetRoadThiefObjective(20, false, true);
            SetRoadThiefObjective(30, true);
        } else if (a_encounter == SpawnEncounter::Thief) {
            SetRoadThiefQuestStage(50);
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The thief could not be reached safely; the encounter is abandoned.",
                "HÄ±rsÄ±za gÃ¼venli biÃ§imde ulaÅŸÄ±lamadÄ±; karÅŸÄ±laÅŸma sona erdi."));
        }
        if (spawned > 0 && a_encounter == SpawnEncounter::CaravanSurvivors) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "Survivors from the attacked caravan are nearby. Speak with the leader.",
                "SaldÄ±rÄ±ya uÄŸrayan kervandan kurtulanlar yakÄ±nda. Liderleriyle konuÅŸ."));
            logger::info("Spawned {} caravan survivors and placed wreckage props at the event-specific route stop.", spawned);
        } else if (spawned > 0 && a_encounter == SpawnEncounter::Alchemist) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The traveling alchemist is nearby. Speak with him.",
                "Gezgin simyacÄ± yakÄ±nda. Onunla konuÅŸ."));
        } else if (spawned > 0 && a_encounter == SpawnEncounter::FriendlyGuideNPC) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The friendly guide is nearby. Speak with him.",
                "Dost rehber yakÄ±nda. Onunla konuÅŸ."));
        } else if (spawned > 0 && a_encounter == SpawnEncounter::KindTravelerNPC) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The kind traveler is nearby. Speak with her.",
                "YardÄ±msever yolcu yakÄ±nda. Onunla konuÅŸ."));
        } else if (spawned > 0 && a_encounter == SpawnEncounter::SmugglerNPC) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The smuggler is waiting nearby. Speak with him.",
                "KaÃ§akÃ§Ä± yakÄ±nda bekliyor. Onunla konuÅŸ."));
        } else if (spawned > 0 && a_encounter == SpawnEncounter::HoundAndChest) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "A stray hound is nearby. Interact with it to see what it found.",
                "YakÄ±nda kayÄ±p bir av kÃ¶peÄŸi var. Ne bulduÄŸunu gÃ¶rmek iÃ§in onunla etkileÅŸime geÃ§."));
        } else if (spawned > 0 && a_encounter == SpawnEncounter::BardNPC) {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The traveling bard is resting nearby. Speak with her.",
                "Gezgin ozan yakÄ±nda dinleniyor. Onunla konuÅŸ."));
        } else if (spawned > 0) {
            const auto* notice = FTTT::Localized(g_travelCostConfig,
                a_encounter == SpawnEncounter::Wolves ? "Wolves attack near your arrival point!" :
                a_encounter == SpawnEncounter::Bandits ? "Bandits ambush you near your arrival point!" :
                a_encounter == SpawnEncounter::Thief ? "A thief attacks near your arrival point!" :
                a_encounter == SpawnEncounter::Werewolf ? "A werewolf attacks near your arrival point!" :
                a_encounter == SpawnEncounter::Vampires ? "Vampires attack in the darkness!" :
                "Imperial and Stormcloak soldiers are fighting nearby!",
                a_encounter == SpawnEncounter::Wolves ? "VarÄ±ÅŸ noktanÄ±n yakÄ±nÄ±nda kurtlar saldÄ±rÄ±yor!" :
                a_encounter == SpawnEncounter::Bandits ? "VarÄ±ÅŸ noktanÄ±n yakÄ±nÄ±nda haydutlar pusu kuruyor!" :
                a_encounter == SpawnEncounter::Thief ? "VarÄ±ÅŸ noktanÄ±n yakÄ±nÄ±nda bir hÄ±rsÄ±z saldÄ±rÄ±yor!" :
                a_encounter == SpawnEncounter::Werewolf ? "VarÄ±ÅŸ noktanÄ±n yakÄ±nÄ±nda bir kurt adam saldÄ±rÄ±yor!" :
                a_encounter == SpawnEncounter::Vampires ? "KaranlÄ±kta vampirler saldÄ±rÄ±yor!" :
                "YakÄ±nda Ä°mparatorluk ve Stormcloak askerleri savaÅŸÄ±yor!");
            RE::DebugNotification(notice);
            logger::info("Spawned {} hostile actors for the travel encounter.", spawned);
        } else {
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "No safe navmesh position was found; encounter skipped.",
                "GÃ¼venli navmesh konumu bulunamadÄ±; karÅŸÄ±laÅŸma atlandÄ±."));
            logger::warn("No safe placement was found for the hostile travel encounter.");
        }
        return spawned;
    }

    void LoseTravelSupplies(RE::PlayerCharacter* a_player, bool a_forceMiscLoss = false);

    RE::ObjectRefHandle FindRandomRecoveryMarker()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return {};
        }
        auto* worldspace = player->GetWorldspace();
        std::vector<RE::ObjectRefHandle> candidates;
        for (const auto& markerHandle : player->GetPlayerRuntimeData().currentMapMarkers) {
            auto markerReference = markerHandle.get();
            auto* marker = markerReference.get();
            if (!marker || !worldspace || marker->GetWorldspace() != worldspace) {
                continue;
            }
            if (auto finalDestination = g_caravanDestination.get(); finalDestination && marker->GetFormID() == finalDestination->GetFormID()) {
                continue;
            }
            if (auto midpoint = g_caravanMidpoint.get(); midpoint && marker->GetFormID() == midpoint->GetFormID()) {
                continue;
            }
            candidates.push_back(markerHandle);
        }
        if (candidates.empty()) {
            for (const auto& markerHandle : player->GetPlayerRuntimeData().currentMapMarkers) {
                auto markerReference = markerHandle.get();
                auto* marker = markerReference.get();
                if (marker && worldspace && marker->GetWorldspace() == worldspace) {
                    candidates.push_back(markerHandle);
                }
            }
        }
        if (candidates.empty()) {
            return {};
        }
        static thread_local std::mt19937 randomEngine{ std::random_device{}() };
        std::uniform_int_distribution<std::size_t> pick(0, candidates.size() - 1);
        return candidates[pick(randomEngine)];
    }

    void CleanupActiveEncounter();

    void FastTravelToDestination(RE::ObjectRefHandle a_destination);

    void ResumeCaravanJourney(bool a_reward)
    {
        auto callback = g_caravanTravelCallback;
        const auto destination = g_caravanDestination;
        if (a_reward) {
            if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                if (auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
                    const auto reward = EventPrice(50);
                    player->AddObjectToContainer(gold, nullptr, reward, nullptr);
                    const auto notification = std::vformat(
                        FTTT::Localized(g_travelCostConfig, "The caravan leader rewards you with {} gold.", "Kervan lideri sana {} altÄ±n Ã¶dÃ¼l verdi."),
                        std::make_format_args(reward));
                    RE::DebugNotification(notification.c_str());
                }
            }
        }

        g_caravanState.store(CaravanState::Inactive, std::memory_order_relaxed);
        g_caravanDialogOpen.store(false, std::memory_order_relaxed);
        g_caravanBanditRefs.clear();
        g_caravanLeader = {};
        g_caravanGuard = {};
        g_alchemistNPC = {};
        g_guideNPC = {};
        g_travelerNPC = {};
        g_smugglerNPC = {};
        g_houndNPC = {};
        g_bardNPC = {};
        g_shelterKeeperNPC = {};
        g_alchemistDialogOpen.store(false, std::memory_order_relaxed);
        g_smugglerDialogOpen.store(false, std::memory_order_relaxed);
        g_bardDialogOpen.store(false, std::memory_order_relaxed);
        g_shelterDialogOpen.store(false, std::memory_order_relaxed);
        g_caravanMidpoint = {};
        g_caravanTravelCallback = {};
        if (!callback || !destination) {
            logger::warn("Could not resume caravan fast travel: callback or original destination was lost.");
            return;
        }
        logger::info("Caravan event resolved; resuming fast travel to {}.",
                     GetMapMarkerName(destination.get().get()));
        FastTravelToDestination(destination);
    }

    void CleanupActiveEncounter();

    void FastTravelToDestination(RE::ObjectRefHandle a_destination)
    {
        auto destRefPtr = a_destination.get();
        auto* destRef = destRefPtr.get();
        auto* vm = RE::SkyrimVM::GetSingleton();
        if (!destRef || !vm || !vm->impl) {
            return;
        }
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            auto& discovered = player->GetPlayerRuntimeData().currentMapMarkers;
            const auto found = std::any_of(discovered.begin(), discovered.end(), [destRef](const auto& h) {
                auto r = h.get();
                return r && r->GetFormID() == destRef->GetFormID();
            });
            if (!found) {
                discovered.push_back(a_destination);
            }
        }
        CleanupActiveEncounter();
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> result;
        if (!vm->impl->DispatchStaticCall(RE::BSFixedString("Game"), RE::BSFixedString("FastTravel"),
                                          RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(destRef)), result)) {
            logger::warn("Could not dispatch Game.FastTravel to destination {:08X}.", destRef->GetFormID());
        }
    }

    class ResumeJourneyCallback final : public RE::IMessageBoxCallback
    {
    public:
        void Run(Message a_message) override
        {
            g_resumeDialogOpen.store(false, std::memory_order_relaxed);
        g_waitingForChestClose.store(false, std::memory_order_relaxed);
            auto destination = g_resumeDestination;
            g_resumeTravelCallback = {};
            g_resumeDestination = {};
            if (a_message == Message::kUnk0 && destination) {
                FastTravelToDestination(destination);
            }
        }
    };

    void ShowResumeJourneyPromptNow()
    {
        if (!g_resumeDestination) {
            return;
        }
        bool expected = false;
        if (!g_resumeDialogOpen.compare_exchange_strong(expected, true, std::memory_order_relaxed)) {
            return;
        }
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ?
                            factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) : nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        auto* messageData = factory ? factory->Create() : nullptr;
        if (!messageData || !tasks) {
            g_resumeDialogOpen.store(false, std::memory_order_relaxed);
        g_waitingForChestClose.store(false, std::memory_order_relaxed);
            return;
        }
        const auto destName = GetMapMarkerName(g_resumeDestination.get().get());
        const auto body = std::vformat(
            FTTT::Localized(g_travelCostConfig,
                "The roadside encounter is over. Continue fast travel to {}, or stay here and walk?",
                "Yol karÅŸÄ±laÅŸmasÄ± sona erdi. {} konumuna hÄ±zlÄ± seyahate devam etmek ister misin, yoksa buradan yÃ¼rÃ¼yerek mi devam edeceksin?"),
            std::make_format_args(destName));
        messageData->callback = RE::make_smart<ResumeJourneyCallback>();
        messageData->buttonText.clear();
        messageData->buttonText.push_back(std::vformat(
            FTTT::Localized(g_travelCostConfig, "Continue to {}", "{} konumuna devam et"),
            std::make_format_args(destName)).c_str());
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Stay here and walk", "Buradan yÃ¼rÃ¼yerek devam et"));
        messageData->unk38 = 0; messageData->unk3C = -1; messageData->unk48 = 10;
        messageData->unk4C = 0; messageData->unk4D = 0; messageData->unk4E = 0; messageData->unk4F = 0;
        tasks->AddTask([messageData, body]() mutable {
            messageData->bodyText = body;
            messageData->QueueMessage();
        });
    }

    void QueueResumeJourneyPrompt()
    {
        if (!g_resumeDestination) {
            return;
        }
        const auto delaySeconds = (std::clamp)(g_travelCostConfig.resumePromptDelaySeconds, 5, 60);
        std::thread([delaySeconds] {
            std::this_thread::sleep_for(std::chrono::seconds(delaySeconds));
            if (!g_resumeDestination) {
                return;
            }
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([] { ShowResumeJourneyPromptNow(); });
            }
        }).detach();
    }

    void HandleCaravanDefeat()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || g_caravanState.load(std::memory_order_relaxed) != CaravanState::Recovering) {
            return;
        }
        player->Resurrect(false, true);
        SetCaravanRescueQuestStage(50);
        if (auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
            const auto carriedGold = player->GetItemCount(gold);
            const auto lostGold = carriedGold - carriedGold / 4;
            if (lostGold > 0) {
                player->RemoveItem(gold, lostGold, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                const auto notification = std::vformat(
                    FTTT::Localized(g_travelCostConfig, "You lost {} gold while escaping the ambush.", "Pusudan kaÃ§arken {} altÄ±n kaybettin."),
                    std::make_format_args(lostGold));
                RE::DebugNotification(notification.c_str());
            }
        }
        // Reuse the protected-item filter for valuables: quest items, weapons,
        // armor, worn and favorited items are never removed.
        LoseTravelSupplies(player, true);
        LoseTravelSupplies(player, true);

        RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
            "You recover at a random discovered location and continue your journey.",
            "Rastgele keÅŸfedilmiÅŸ bir yerde kendine gelip yolculuÄŸuna devam ediyorsun."));
        const auto recoveryMarker = FindRandomRecoveryMarker();
        if (recoveryMarker && g_caravanTravelCallback) {
            g_caravanWaitingForRecoveryArrival.store(true, std::memory_order_relaxed);
            ContinueVanillaTravel(g_caravanTravelCallback, Message::kUnk1, recoveryMarker);
        } else {
            ResumeCaravanJourney(false);
        }
    }

    class CaravanConversationCallback final : public RE::IMessageBoxCallback
    {
    public:
        explicit CaravanConversationCallback(bool a_rewardConversation) : rewardConversation_(a_rewardConversation) {}

        void Run(Message a_message) override
        {
            g_caravanDialogOpen.store(false, std::memory_order_relaxed);
            if (g_caravanState.load(std::memory_order_relaxed) == CaravanState::Inactive) {
                return;
            }
            if (!rewardConversation_) {
                if (a_message != Message::kUnk0) {
                    SetCaravanRescueQuestStage(50);
                    ResumeCaravanJourney(false);
                    return;
                }
                g_caravanState.store(CaravanState::Fighting, std::memory_order_relaxed);
                SetCaravanRescueQuestStage(20);
                g_caravanBanditRefs.clear();
                const auto spawned = SpawnEncounterAtArrival(SpawnEncounter::Bandits);
                if (spawned == 0) {
                    g_caravanState.store(CaravanState::NeedsHelp, std::memory_order_relaxed);
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                        "No safe position was found for the bandits. Speak with the caravan leader to try again.",
                        "Haydutlar iÃ§in gÃ¼venli bir nokta bulunamadÄ±. Tekrar denemek iÃ§in kervan lideriyle konuÅŸ."));
                } else {
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                        "Bandits rush the caravan survivors! Defeat them, then speak with the leader.",
                        "Haydutlar kervan kurtulanlarÄ±na saldÄ±rÄ±yor! OnlarÄ± yen, ardÄ±ndan liderle konuÅŸ."));
                }
                return;
            }
            SetCaravanRescueQuestStage(a_message == Message::kUnk0 ? 40 : 50);
            ResumeCaravanJourney(a_message == Message::kUnk0);
        }

    private:
        bool rewardConversation_{};
    };

    bool QueueCaravanConversation()
    {
        const auto state = g_caravanState.load(std::memory_order_relaxed);
        const auto rewardConversation = state == CaravanState::RewardReady;
        if (state != CaravanState::NeedsHelp && !rewardConversation) {
            return false;
        }
        bool expected = false;
        if (!g_caravanDialogOpen.compare_exchange_strong(expected, true, std::memory_order_relaxed)) {
            return false;
        }
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ?
                            factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) : nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        auto* messageData = factory ? factory->Create() : nullptr;
        if (!messageData || !tasks) {
            g_caravanDialogOpen.store(false, std::memory_order_relaxed);
            return false;
        }

        const auto body = rewardConversation ?
            FTTT::Localized(g_travelCostConfig,
                "Caravan leader: You drove off the bandits and saved what remained of our goods. Please, take a reward for your help.",
                "Kervan lideri: HaydutlarÄ± pÃ¼skÃ¼rtÃ¼p kalan mallarÄ±mÄ±zÄ± kurtardÄ±n. LÃ¼tfen yardÄ±mÄ±nÄ±n karÅŸÄ±lÄ±ÄŸÄ± olarak Ã¶dÃ¼lÃ¼ kabul et.") :
            FTTT::Localized(g_travelCostConfig,
                "Wounded caravan leader: Our caravan was robbed and my companion is hurt. Help us drive off the bandits and I will reward you.",
                "YaralÄ± kervan lideri: KervanÄ±mÄ±z soyuldu, yol arkadaÅŸÄ±m yaralÄ±. HaydutlarÄ± pÃ¼skÃ¼rtmemize yardÄ±m et; seni Ã¶dÃ¼llendireceÄŸim.");
        const auto first = rewardConversation ?
            FTTT::Localized(g_travelCostConfig, "Accept the reward", "Ã–dÃ¼lÃ¼ kabul et") :
            FTTT::Localized(g_travelCostConfig, "Help fight the bandits", "Haydutlarla savaÅŸmaya yardÄ±m et");
        const auto second = rewardConversation ?
            FTTT::Localized(g_travelCostConfig, "Decline and continue", "Reddet ve devam et") :
            FTTT::Localized(g_travelCostConfig, "Leave the survivors", "KurtulanlarÄ± bÄ±rak");
        messageData->callback = RE::make_smart<CaravanConversationCallback>(rewardConversation);
        messageData->buttonText.clear();
        messageData->buttonText.push_back(first);
        messageData->buttonText.push_back(second);
        messageData->unk38 = 0;
        messageData->unk3C = -1;
        messageData->unk48 = 10;
        messageData->unk4C = 0;
        messageData->unk4D = 0;
        messageData->unk4E = 0;
        messageData->unk4F = 0;
        tasks->AddTask([messageData, body]() mutable {
            messageData->bodyText = body;
            messageData->QueueMessage();
        });
        return true;
    }

    class AlchemistConversationCallback final : public RE::IMessageBoxCallback
    {
    public:
        void Run(Message a_message) override
        {
            g_alchemistDialogOpen.store(false, std::memory_order_relaxed);
            if (a_message == Message::kUnk0) {
                auto* player = RE::PlayerCharacter::GetSingleton();
                auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Fu);
                auto* healthPotion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EADDu);
                auto* magickaPotion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EAE0u);
                auto* staminaPotion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EAE5u);
                const auto price = EventPrice(15);
                if (player && gold && healthPotion && player->GetItemCount(gold) >= price) {
                    player->RemoveItem(gold, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                    player->AddObjectToContainer(healthPotion, nullptr, 1, nullptr);
                    if (magickaPotion) {
                        player->AddObjectToContainer(magickaPotion, nullptr, 1, nullptr);
                    }
                    if (staminaPotion) {
                        player->AddObjectToContainer(staminaPotion, nullptr, 1, nullptr);
                    }
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                        "Purchased healing, magicka, and stamina potions.",
                        "1 iyileÅŸtirme, 1 magicka ve 1 stamina iksiri satÄ±n aldÄ±n."));
                } else {
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "You do not have enough gold.", "Yeterli altÄ±nÄ±n yok."));
                }
            }
            SetEventQuestStage(0x809u, 20, 10);
            QueueResumeJourneyPrompt();
        }
    };

    bool QueueAlchemistConversation()
    {
        bool expected = false;
        if (!g_alchemistDialogOpen.compare_exchange_strong(expected, true, std::memory_order_relaxed)) {
            return false;
        }
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ?
                            factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) : nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        auto* messageData = factory ? factory->Create() : nullptr;
        if (!messageData || !tasks) {
            g_alchemistDialogOpen.store(false, std::memory_order_relaxed);
            return false;
        }
        const auto price = EventPrice(15);
        const auto body = FormatPriceText(
            "Traveling Alchemist: Greetings, traveler. I can sell you a bundle of 1 healing, 1 magicka, and 1 stamina potion for {} gold.",
            "Gezgin SimyacÄ±: Selam yolcu. Elimde 1 iyileÅŸtirme, 1 magicka ve 1 stamina iksirinden oluÅŸan bir paket var; {} altÄ±na senin olabilir.", price);
        const auto first = FormatPriceText("Buy potion bundle ({} gold)", "Ä°ksir paketini al ({} altÄ±n)", price);
        messageData->callback = RE::make_smart<AlchemistConversationCallback>();
        messageData->buttonText.clear();
        messageData->buttonText.push_back(first.c_str());
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "No thanks", "HayÄ±r, teÅŸekkÃ¼rler"));
        messageData->unk38 = 0;
        messageData->unk3C = -1;
        messageData->unk48 = 10;
        messageData->unk4C = 0;
        messageData->unk4D = 0;
        messageData->unk4E = 0;
        messageData->unk4F = 0;
        tasks->AddTask([messageData, body]() mutable {
            messageData->bodyText = body;
            messageData->QueueMessage();
        });
        return true;
    }

    class SmugglerConversationCallback final : public RE::IMessageBoxCallback
    {
    public:
        void Run(Message a_message) override
        {
            g_smugglerDialogOpen.store(false, std::memory_order_relaxed);
            const auto choice = static_cast<std::int32_t>(a_message);
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Fu);
            const auto price = EventPrice(30);
            if (choice == 0 && player && gold && player->GetItemCount(gold) >= price) {
                player->RemoveItem(gold, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                if (auto* skooma = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00057A7Au)) player->AddObjectToContainer(skooma, nullptr, 1, nullptr);
                if (auto* lockpick = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Au)) player->AddObjectToContainer(lockpick, nullptr, 3, nullptr);
                if (auto* ruby = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00063B42u)) player->AddObjectToContainer(ruby, nullptr, 1, nullptr);
                RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "Bought smuggler goods.", "KaÃ§akÃ§Ä± mallarÄ± satÄ±n alÄ±ndÄ±."));
            } else if (choice == 1 && GetPlayerSpeechLevel() >= 35 && player) {
                if (auto* lockpick = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Au)) player->AddObjectToContainer(lockpick, nullptr, 3, nullptr);
                if (auto* ruby = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00063B42u)) player->AddObjectToContainer(ruby, nullptr, 1, nullptr);
                RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "You intimidated the smuggler and took his valuables.", "KaÃ§akÃ§Ä±yÄ± korkutup deÄŸerli eÅŸyalarÄ±nÄ± aldÄ±n."));
            }
            SetEventQuestStage(0x815u, 20, 10);
            QueueResumeJourneyPrompt();
        }
    };

    bool QueueSmugglerConversation()
    {
        bool expected = false;
        if (!g_smugglerDialogOpen.compare_exchange_strong(expected, true, std::memory_order_relaxed)) return false;
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ? factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) : nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        auto* messageData = factory ? factory->Create() : nullptr;
        if (!messageData || !tasks) {
            g_smugglerDialogOpen.store(false, std::memory_order_relaxed);
            return false;
        }
        const auto price = EventPrice(30);
        const auto body = FormatPriceText(
            "Smuggler: Keep your voice down. Want some Skooma, lockpicks, and a ruby for {} gold?",
            "KaÃ§akÃ§Ä±: Sesini alÃ§alt. {} altÄ±na Skooma, maymuncuk ve yakut ister misin?", price);
        const auto first = FormatPriceText("Buy contraband ({} gold)", "KaÃ§ak mal al ({} altÄ±n)", price);
        messageData->callback = RE::make_smart<SmugglerConversationCallback>();
        messageData->buttonText.clear();
        messageData->buttonText.push_back(first.c_str());
        if (GetPlayerSpeechLevel() >= 35) {
            messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "[Speech 35+] Hand over the goods", "[Hitabet 35+] MallarÄ± teslim et"));
        }
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Leave", "AyrÄ±l"));
        messageData->unk38 = 0; messageData->unk3C = -1; messageData->unk48 = 10;
        messageData->unk4C = 0; messageData->unk4D = 0; messageData->unk4E = 0; messageData->unk4F = 0;
        tasks->AddTask([messageData, body]() mutable { messageData->bodyText = body; messageData->QueueMessage(); });
        return true;
    }

    class BardConversationCallback final : public RE::IMessageBoxCallback
    {
    public:
        void Run(Message a_message) override
        {
            g_bardDialogOpen.store(false, std::memory_order_relaxed);
            if (a_message == Message::kUnk0) {
                auto* player = RE::PlayerCharacter::GetSingleton();
                auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Fu);
                if (player && gold && player->GetItemCount(gold) >= 10) {
                    player->RemoveItem(gold, 10, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                    if (auto* mead = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00034C5Du)) player->AddObjectToContainer(mead, nullptr, 1, nullptr);
                    if (auto* potion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EADDu)) player->AddObjectToContainer(potion, nullptr, 1, nullptr);
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "The bard sang for you and shared mead and a potion.", "Ozan senin iÃ§in ÅŸarkÄ± sÃ¶yledi, bal ÅŸarabÄ± ve iksir ikram etti."));
                }
            }
            SetEventQuestStage(0x817u, 20, 10);
            QueueResumeJourneyPrompt();
        }
    };

    bool QueueBardConversation()
    {
        bool expected = false;
        if (!g_bardDialogOpen.compare_exchange_strong(expected, true, std::memory_order_relaxed)) return false;
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ? factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) : nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        auto* messageData = factory ? factory->Create() : nullptr;
        if (!messageData || !tasks) {
            g_bardDialogOpen.store(false, std::memory_order_relaxed);
            return false;
        }
        const auto body = FTTT::Localized(g_travelCostConfig,
            "Traveling Bard: Care to rest by the road and hear a tale for 10 gold?",
            "Gezgin Ozan: Yol kenarÄ±nda dinlenip 10 altÄ±na bir ÅŸarkÄ± dinlemek ister misin?");
        messageData->callback = RE::make_smart<BardConversationCallback>();
        messageData->buttonText.clear();
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Tip 10 gold and listen", "10 altÄ±n bahÅŸiÅŸ ver ve dinle"));
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Maybe later", "Belki sonra"));
        messageData->unk38 = 0; messageData->unk3C = -1; messageData->unk48 = 10;
        messageData->unk4C = 0; messageData->unk4D = 0; messageData->unk4E = 0; messageData->unk4F = 0;
        tasks->AddTask([messageData, body]() mutable { messageData->bodyText = body; messageData->QueueMessage(); });
        return true;
    }

    class ShelterConversationCallback final : public RE::IMessageBoxCallback
    {
    public:
        void Run(Message a_message) override
        {
            g_shelterDialogOpen.store(false, std::memory_order_relaxed);
            if (a_message == Message::kUnk0) {
                if (auto* sky = RE::Sky::GetSingleton()) {
                    sky->ResetWeather();
                }
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    if (auto* food = RE::TESForm::LookupByID<RE::TESBoundObject>(0x000722BDu)) {
                        player->AddObjectToContainer(food, nullptr, 1, nullptr);
                    }
                }
                RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                    "You waited out the storm by the shelter and shared a warm meal.",
                    "BarÄ±nakta fÄ±rtÄ±nanÄ±n dinmesini bekledin ve sÄ±cak yemek yedin."));
            }
            SetEventQuestStage(0x80Bu, 20, 10);
            QueueResumeJourneyPrompt();
        }
    };

    bool QueueShelterConversation()
    {
        bool expected = false;
        if (!g_shelterDialogOpen.compare_exchange_strong(expected, true, std::memory_order_relaxed)) return false;
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ? factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) : nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        auto* messageData = factory ? factory->Create() : nullptr;
        if (!messageData || !tasks) {
            g_shelterDialogOpen.store(false, std::memory_order_relaxed);
            return false;
        }
        const auto body = FTTT::Localized(g_travelCostConfig,
            "Shelter Keeper: The storm is fierce outside. Rest inside the tent until it clears?",
            "BarÄ±nak BekÃ§isi: DÄ±ÅŸarÄ±da fÄ±rtÄ±na Ã§ok ÅŸiddetli. Hava aÃ§Ä±lana kadar Ã§adÄ±rda dinlenmek ister misin?");
        messageData->callback = RE::make_smart<ShelterConversationCallback>();
        messageData->buttonText.clear();
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Wait out the storm", "FÄ±rtÄ±na dinene kadar dinlen"));
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Move on", "Yoluna devam et"));
        messageData->unk38 = 0; messageData->unk3C = -1; messageData->unk48 = 10;
        messageData->unk4C = 0; messageData->unk4D = 0; messageData->unk4E = 0; messageData->unk4F = 0;
        tasks->AddTask([messageData, body]() mutable { messageData->bodyText = body; messageData->QueueMessage(); });
        return true;
    }

    class CaravanActivationEventSink final : public RE::BSTEventSink<RE::TESActivateEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_event,
                                               RE::BSTEventSource<RE::TESActivateEvent>*) override
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* activated = a_event && a_event->objectActivated ? a_event->objectActivated.get() : nullptr;
            auto* activator = a_event && a_event->actionRef ? a_event->actionRef.get() : nullptr;
            if (!player || activator != player || !activated) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto alchemist = g_alchemistNPC.get(); alchemist && alchemist->GetFormID() == activated->GetFormID()) {
                auto* alchActor = alchemist->As<RE::Actor>();
                if (alchActor && !alchActor->IsDead()) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] { QueueAlchemistConversation(); });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto guide = g_guideNPC.get(); guide && guide->GetFormID() == activated->GetFormID()) {
                auto* guideActor = guide->As<RE::Actor>();
                if (guideActor && !guideActor->IsDead()) {
                    g_guideNPC = {};
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] {
                            if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                                if (auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Fu)) {
                                    p->AddObjectToContainer(gold, nullptr, 15, nullptr);
                                }
                                if (auto* potion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EADDu)) {
                                    p->AddObjectToContainer(potion, nullptr, 1, nullptr);
                                }
                            }
                            SetEventQuestStage(0x80Eu, 20, 10);
                            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                                "The guide gave you 15 gold and a healing potion.",
                                "Rehber sana 15 altÄ±n ve bir iyileÅŸtirme iksiri verdi."));
                            QueueResumeJourneyPrompt();
                        });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto traveler = g_travelerNPC.get(); traveler && traveler->GetFormID() == activated->GetFormID()) {
                auto* travActor = traveler->As<RE::Actor>();
                if (travActor && !travActor->IsDead()) {
                    g_travelerNPC = {};
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] {
                            if (auto* p = RE::PlayerCharacter::GetSingleton()) {
                                if (auto* potion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EADDu)) {
                                    p->AddObjectToContainer(potion, nullptr, 1, nullptr);
                                }
                                if (auto* bread = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00065C97u)) {
                                    p->AddObjectToContainer(bread, nullptr, 1, nullptr);
                                }
                                if (auto* apple = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00064B2Eu)) {
                                    p->AddObjectToContainer(apple, nullptr, 2, nullptr);
                                }
                            }
                            SetEventQuestStage(0x810u, 20, 10);
                            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                                "The traveler shared a healing potion and travel rations.",
                                "Yolcu seninle bir iyileÅŸtirme iksiri ve yol erzaÄŸÄ± paylaÅŸtÄ±."));
                            QueueResumeJourneyPrompt();
                        });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto keeper = g_shelterKeeperNPC.get(); keeper && keeper->GetFormID() == activated->GetFormID()) {
                auto* keeperActor = keeper->As<RE::Actor>();
                if (keeperActor && !keeperActor->IsDead()) {
                    if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([] { QueueShelterConversation(); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto smuggler = g_smugglerNPC.get(); smuggler && smuggler->GetFormID() == activated->GetFormID()) {
                auto* smugglerActor = smuggler->As<RE::Actor>();
                if (smugglerActor && !smugglerActor->IsDead()) {
                    if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([] { QueueSmugglerConversation(); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto bard = g_bardNPC.get(); bard && bard->GetFormID() == activated->GetFormID()) {
                auto* bardActor = bard->As<RE::Actor>();
                if (bardActor && !bardActor->IsDead()) {
                    if (auto* tasks = SKSE::GetTaskInterface()) tasks->AddTask([] { QueueBardConversation(); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto hound = g_houndNPC.get(); hound && hound->GetFormID() == activated->GetFormID()) {
                auto* houndActor = hound->As<RE::Actor>();
                if (houndActor && !houndActor->IsDead()) {
                    g_houndNPC = {};
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] {
                            auto* p = RE::PlayerCharacter::GetSingleton();
                            auto* cell = p ? p->GetParentCell() : nullptr;
                            auto* handler = RE::TESDataHandler::GetSingleton();
                            if (p && cell && handler) {
                                if (auto* chestBase = handler->LookupForm<RE::TESObjectCONT>(0x0003AC21u, "Skyrim.esm")) {
                                    if (auto chestRef = p->PlaceObjectAtMe(chestBase, false); chestRef && chestRef->GetParentCell() == cell) {
                                        const auto pos = p->GetPosition();
                                        chestRef->SetPosition(GroundedEncounterPosition(cell, { pos.x + 120.0f, pos.y + 60.0f, pos.z }, pos.z));
                                        if (auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000Fu)) chestRef->AddObjectToContainer(gold, nullptr, 45, nullptr);
                                        if (auto* garnet = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00063B45u)) chestRef->AddObjectToContainer(garnet, nullptr, 1, nullptr);
                                        if (auto* potion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EADDu)) chestRef->AddObjectToContainer(potion, nullptr, 1, nullptr);
                                        g_activeEncounterRefs.push_back(chestRef->GetHandle());
                                    }
                                }
                            }
                            SetEventQuestStage(0x816u, 20, 10);
                            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                                "The hound led you to a hidden chest nearby!",
                                "KÃ¶pek seni yakÄ±ndaki gizli bir sandÄ±ÄŸa gÃ¶tÃ¼rdÃ¼!"));
                            QueueResumeJourneyPrompt();
                        });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            auto leader = g_caravanLeader.get();
            auto guard = g_caravanGuard.get();
            auto* leaderActor = leader ? leader->As<RE::Actor>() : nullptr;
            if (((!leader || leader->GetFormID() != activated->GetFormID()) &&
                 (!guard || guard->GetFormID() != activated->GetFormID()))) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (!leaderActor || leaderActor->IsDead()) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const auto state = g_caravanState.load(std::memory_order_relaxed);
            if (state != CaravanState::NeedsHelp && state != CaravanState::RewardReady) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([] { QueueCaravanConversation(); });
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    void CleanupActiveEncounter()
    {
        for (auto& handle : g_activeEncounterRefs) {
            if (auto reference = handle.get()) {
                reference->SetDelete(true);
            }
        }
        const bool hadThief = !g_thiefEncounterRefs.empty();
        g_activeEncounterRefs.clear();
        g_thiefEncounterRefs.clear();
        g_caravanBanditRefs.clear();
        g_questEnemyRefs.clear();
        const auto activeCombatQuest = g_activeCombatQuestFormID.exchange(0, std::memory_order_relaxed);
        g_caravanLeader = {};
        g_caravanGuard = {};
        g_alchemistNPC = {};
        g_guideNPC = {};
        g_travelerNPC = {};
        g_smugglerNPC = {};
        g_houndNPC = {};
        g_bardNPC = {};
        g_shelterKeeperNPC = {};
        g_alchemistDialogOpen.store(false, std::memory_order_relaxed);
        g_smugglerDialogOpen.store(false, std::memory_order_relaxed);
        g_bardDialogOpen.store(false, std::memory_order_relaxed);
        g_shelterDialogOpen.store(false, std::memory_order_relaxed);
        if (hadThief) {
            SetRoadThiefObjective(30, false);
            SetRoadThiefQuestStage(50);
        }
        if (activeCombatQuest != 0) {
            SetEventQuestStage(activeCombatQuest, activeCombatQuest == 0x806u ? 30u : 40u, 20);
        }
        const auto caravanState = g_caravanState.load(std::memory_order_relaxed);
        if (caravanState == CaravanState::NeedsHelp || caravanState == CaravanState::Fighting ||
            caravanState == CaravanState::RewardReady) {
            g_caravanState.store(CaravanState::Inactive, std::memory_order_relaxed);
            g_caravanDialogOpen.store(false, std::memory_order_relaxed);
            g_caravanTravelCallback = {};
            g_caravanDestination = {};
            g_caravanMidpoint = {};
            SetCaravanRescueQuestStage(50);
        }
    }

    class RoadThiefDeathEventSink final : public RE::BSTEventSink<RE::TESDeathEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event,
                                               RE::BSTEventSource<RE::TESDeathEvent>*) override
        {
            if (!a_event || !a_event->dead || !a_event->actorDying) {
                return RE::BSEventNotifyControl::kContinue;
            }
            const auto dyingFormID = a_event->actorDying->GetFormID();
            if (!g_thiefEncounterRefs.empty()) {
                const auto belongsToThiefEncounter = std::any_of(g_thiefEncounterRefs.begin(), g_thiefEncounterRefs.end(), [dyingFormID](const auto& handle) {
                    const auto reference = handle.get();
                    return reference && reference->GetFormID() == dyingFormID;
                });
                if (belongsToThiefEncounter) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] {
                            SetRoadThiefObjective(30, false, true);
                            SetRoadThiefQuestStage(30);
                            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                                "The roadside thief is defeated.", "Yol hÄ±rsÄ±zÄ±nÄ± yendin."));
                            QueueResumeJourneyPrompt();
                        });
                    }
                    g_thiefEncounterRefs.clear();
                }
            }
            if (!g_questEnemyRefs.empty()) {
                const auto belongsToQuest = std::any_of(g_questEnemyRefs.begin(), g_questEnemyRefs.end(), [dyingFormID](const auto& handle) {
                    const auto reference = handle.get();
                    return reference && reference->GetFormID() == dyingFormID;
                });
                if (belongsToQuest) {
                    std::erase_if(g_questEnemyRefs, [dyingFormID](const auto& handle) {
                        const auto reference = handle.get();
                        return !reference || reference->GetFormID() == dyingFormID;
                    });
                    if (g_questEnemyRefs.empty()) {
                        const auto questID = g_activeCombatQuestFormID.exchange(0, std::memory_order_relaxed);
                        if (questID != 0) {
                            if (auto* tasks = SKSE::GetTaskInterface()) {
                                tasks->AddTask([questID] {
                                    SetEventQuestStage(questID, 30, 20);
                                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                                        "Roadside encounter threat defeated.", "Yol karÅŸÄ±laÅŸmasÄ± tehdidi ortadan kaldÄ±rÄ±ldÄ±."));
                                    QueueResumeJourneyPrompt();
                                });
                            }
                        }
                    }
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    class CaravanBattleEventSink final : public RE::BSTEventSink<RE::TESDeathEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event,
                                               RE::BSTEventSource<RE::TESDeathEvent>*) override
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* dying = a_event && a_event->actorDying ? a_event->actorDying.get() : nullptr;
            if (!a_event || !a_event->dead || !dying || !player) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (dying == player && g_caravanState.load(std::memory_order_relaxed) == CaravanState::Fighting) {
                auto expected = CaravanState::Fighting;
                if (g_caravanState.compare_exchange_strong(expected, CaravanState::Recovering, std::memory_order_relaxed)) {
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] { HandleCaravanDefeat(); });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            if (g_caravanState.load(std::memory_order_relaxed) != CaravanState::Fighting) {
                return RE::BSEventNotifyControl::kContinue;
            }

            const auto dyingFormID = dying->GetFormID();
            if (auto leader = g_caravanLeader.get(); leader && leader->GetFormID() == dyingFormID) {
                g_caravanState.store(CaravanState::Inactive, std::memory_order_relaxed);
                g_caravanDialogOpen.store(false, std::memory_order_relaxed);
                g_caravanBanditRefs.clear();
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([] {
                        SetCaravanRescueQuestStage(50);
                        RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                            "The caravan leader was killed! You failed to protect the caravan.",
                            "Kervan lideri Ã¶ldÃ¼! KervanÄ± koruyamadÄ±n."));
                    });
                }
                logger::info("Caravan leader died during combat; caravan rescue quest failed.");
                return RE::BSEventNotifyControl::kContinue;
            }
            const auto belongsToCaravanFight = std::any_of(g_caravanBanditRefs.begin(), g_caravanBanditRefs.end(), [dyingFormID](const auto& handle) {
                const auto reference = handle.get();
                return reference && reference->GetFormID() == dyingFormID;
            });
            if (!belongsToCaravanFight) {
                return RE::BSEventNotifyControl::kContinue;
            }
            std::erase_if(g_caravanBanditRefs, [dyingFormID](const auto& handle) {
                const auto reference = handle.get();
                return !reference || reference->GetFormID() == dyingFormID;
            });
            if (g_caravanBanditRefs.empty()) {
                g_caravanState.store(CaravanState::RewardReady, std::memory_order_relaxed);
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([] {
                        SetCaravanRescueQuestStage(30);
                        RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                            "The last bandit is down. Speak with the caravan leader to collect your reward.",
                            "Son haydut da dÃ¼ÅŸtÃ¼. Ã–dÃ¼lÃ¼nÃ¼ almak iÃ§in kervan lideriyle konuÅŸ."));
                    });
                }
                logger::info("Caravan ambush won; waiting for the player to speak with the leader.");
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    void ProcessPendingArrival()
    {
        const auto pending = g_pendingSpawnEncounter.exchange(0, std::memory_order_relaxed);
        const auto arrivalEvent = g_pendingArrivalEvent.exchange(-1, std::memory_order_relaxed);
        const auto deadline = g_pendingSpawnDeadlineMs.exchange(0, std::memory_order_relaxed);
        if (pending > 0) {
            logger::info("Fast travel arrived with pending encounter {} (event={}, deadline remaining={} ms).",
                         pending, arrivalEvent, deadline - SteadyMilliseconds());
        }
        if (pending == 0 || deadline < SteadyMilliseconds()) {
            if (pending > 0) {
                logger::warn("Arrival encounter {} expired before arrival.", pending);
                if (arrivalEvent == static_cast<std::int32_t>(RoadEvent::RescueCaravan)) {
                    SetCaravanRescueQuestStage(50);
                    g_caravanState.store(CaravanState::Inactive, std::memory_order_relaxed);
                }
            }
            if (g_caravanWaitingForRecoveryArrival.exchange(false, std::memory_order_relaxed)) {
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([] { ResumeCaravanJourney(false); });
                }
            }
            if (const auto arrivalQuest = g_pendingArrivalQuestFormID.exchange(0, std::memory_order_relaxed); arrivalQuest != 0) {
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([arrivalQuest] {
                        SetEventQuestStage(arrivalQuest, 20, 10);
                    });
                }
            }
            return;
        }
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([pending, arrivalEvent] {
                if (arrivalEvent == static_cast<std::int32_t>(RoadEvent::RescueCaravan) &&
                    pending == static_cast<std::int32_t>(SpawnEncounter::CaravanSurvivors)) {
                    const auto spawned = SpawnEncounterAtArrival(SpawnEncounter::CaravanSurvivors);
                    if (spawned >= 1 && g_caravanLeader) {
                        g_caravanState.store(CaravanState::NeedsHelp, std::memory_order_relaxed);
                        SetCaravanRescueQuestStage(10);
                    } else {
                        logger::error("Caravan survivor spawn failed: only {} actors were placed.", spawned);
                        SetCaravanRescueQuestStage(50);
                        g_caravanState.store(CaravanState::Inactive, std::memory_order_relaxed);
                        ResumeCaravanJourney(false);
                    }
                } else if (pending == static_cast<std::int32_t>(SpawnEncounter::WagonCache)) {
                    if (SpawnEncounterAtArrival(SpawnEncounter::WagonCache) > 0) {
                        g_waitingForChestClose.store(true, std::memory_order_relaxed);
                    }
                    SetEventQuestStage(0x80Au, 20, 10);
                } else if (pending == static_cast<std::int32_t>(SpawnEncounter::DiscoveryChest)) {
                    if (SpawnEncounterAtArrival(SpawnEncounter::DiscoveryChest) > 0) {
                        g_waitingForChestClose.store(true, std::memory_order_relaxed);
                    }
                    SetEventQuestStage(0x807u, 20, 10);
                } else if (pending == static_cast<std::int32_t>(SpawnEncounter::ShelterCamp)) {
                    if (SpawnEncounterAtArrival(SpawnEncounter::ShelterCamp) == 0) {
                        SetEventQuestStage(0x80Bu, 20, 10);
                    }
                } else if (pending == static_cast<std::int32_t>(SpawnEncounter::LostBag)) {
                    if (SpawnEncounterAtArrival(SpawnEncounter::LostBag) > 0) {
                        g_waitingForChestClose.store(true, std::memory_order_relaxed);
                    }
                    SetEventQuestStage(0x80Cu, 20, 10);
                } else if (pending == static_cast<std::int32_t>(SpawnEncounter::HiddenCacheChest)) {
                    if (SpawnEncounterAtArrival(SpawnEncounter::HiddenCacheChest) > 0) {
                        g_waitingForChestClose.store(true, std::memory_order_relaxed);
                    }
                    SetEventQuestStage(0x80Fu, 20, 10);
                } else {
                    SpawnEncounterAtArrival(static_cast<SpawnEncounter>(pending));
                }
            });
        }
    }

    class FastTravelEndEventSink final : public RE::BSTEventSink<RE::TESFastTravelEndEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESFastTravelEndEvent* a_event,
                                              RE::BSTEventSource<RE::TESFastTravelEndEvent>*) override
        {
            if (a_event) {
                ProcessPendingArrival();
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    class TravelArrivalEventSink final : public RE::BSTEventSink<RE::TESCellAttachDetachEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESCellAttachDetachEvent* a_event,
                                              RE::BSTEventSource<RE::TESCellAttachDetachEvent>*) override
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!a_event || !player || a_event->reference.get() != player) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (!a_event->attached) {
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([] { CleanupActiveEncounter(); });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            ProcessPendingArrival();
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    class ContainerCloseEventSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
                                              RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (a_event && !a_event->opening && a_event->menuName == RE::ContainerMenu::MENU_NAME) {
                if (g_waitingForChestClose.exchange(false, std::memory_order_relaxed)) {
                    QueueResumeJourneyPrompt();
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    ContainerCloseEventSink g_containerCloseEventSink;
    FastTravelEndEventSink g_fastTravelEndEventSink;
    TravelArrivalEventSink g_travelArrivalEventSink;
    RoadThiefDeathEventSink g_roadThiefDeathEventSink;
    CaravanBattleEventSink g_caravanBattleEventSink;
    CaravanActivationEventSink g_caravanActivationEventSink;

    enum class EventCategory : std::int32_t
    {
        Safe,
        Hostile,
        Unexpected,
        Positive,
        Failure
    };

    enum class RouteRegion : std::int32_t
    {
        Other,
        Falkreath,
        Winterhold,
        Whiterun,
        Rift
    };

    RouteRegion GetRouteRegion() noexcept
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        auto* location = cell ? cell->GetLocation() : nullptr;
        for (auto* current = location; current; current = current->parentLoc) {
            const auto* rawName = current->GetFullName();
            if (!rawName) {
                continue;
            }
            std::string name{ rawName };
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (name.find("falkreath") != std::string::npos) return RouteRegion::Falkreath;
            if (name.find("winterhold") != std::string::npos || name.find("winter hold") != std::string::npos) return RouteRegion::Winterhold;
            if (name.find("whiterun") != std::string::npos) return RouteRegion::Whiterun;
            if (name.find("rift") != std::string::npos) return RouteRegion::Rift;
        }
        return RouteRegion::Other;
    }

    RoadEvent PickWeightedEvent(const std::vector<std::pair<RoadEvent, std::int32_t>>& a_events,
                                std::mt19937& a_randomEngine)
    {
        std::int32_t total{};
        for (const auto& [event, weight] : a_events) {
            (void)event;
            total += (std::max)(0, weight);
        }
        if (total <= 0) {
            return RoadEvent::SafeJourney;
        }
        std::uniform_int_distribution<std::int32_t> pick(1, total);
        auto roll = pick(a_randomEngine);
        for (const auto& [event, weight] : a_events) {
            roll -= (std::max)(0, weight);
            if (roll <= 0) {
                return event;
            }
        }
        return RoadEvent::SafeJourney;
    }

    RoadEvent SelectRoadEvent(bool a_testMode, std::int32_t a_riskPercent, RE::FormID a_targetFormID)
    {
        constexpr auto eventCount = static_cast<std::int32_t>(RoadEvent::Count);
        if (a_testMode) {
            const auto selected = (std::clamp)(g_travelCostConfig.eventTestIndex, 0, eventCount - 1);
            g_lastRoadEventRoll.store(selected + 1, std::memory_order_relaxed);
            g_lastRoadEventTriggered.store(true, std::memory_order_relaxed);
            g_lastRoadEventType.store(selected, std::memory_order_relaxed);
            return static_cast<RoadEvent>(selected);
        }
        if (a_targetFormID != 0 &&
            g_lockedDestinationFormID.load(std::memory_order_relaxed) == a_targetFormID) {
            const auto locked = g_lockedRoadEvent.load(std::memory_order_relaxed);
            if (locked >= 0 && locked < eventCount) {
                g_lastRoadEventType.store(locked, std::memory_order_relaxed);
                g_lastRoadEventTriggered.store(true, std::memory_order_relaxed);
                return static_cast<RoadEvent>(locked);
            }
        }

        static thread_local std::mt19937 randomEngine{ std::random_device{}() };
        auto safe = 5;
        auto hostile = 35;
        auto unexpected = 30;
        auto positive = 22;
        auto failure = 8;
        const auto maximum = (std::max)(1, g_travelCostConfig.maximumRiskPercent - g_travelCostConfig.baseRiskPercent);
        const auto riskFactor = (std::clamp)(
            static_cast<double>(a_riskPercent - g_travelCostConfig.baseRiskPercent) / maximum, 0.0, 1.0);
        const auto boost = [&safe](int& a_weight, int a_amount) {
            const auto amount = (std::min)(safe, a_amount);
            a_weight += amount;
            safe -= amount;
        };
        boost(hostile, static_cast<int>(std::lround(riskFactor * 10.0)));
        boost(failure, static_cast<int>(std::lround(riskFactor * 8.0)));

        const auto night = IsNightTime();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* cell = player ? player->GetParentCell() : nullptr;
        const auto* sky = RE::Sky::GetSingleton();
        const auto badWeather = sky && cell && !cell->IsInteriorCell() && (sky->IsRaining() || sky->IsSnowing());
        if (night) boost(hostile, 4);
        if (badWeather) boost(unexpected, 5);

        const auto region = GetRouteRegion();
        if (region == RouteRegion::Falkreath || region == RouteRegion::Rift) {
            boost(hostile, 4);
        } else if (region == RouteRegion::Winterhold) {
            boost(unexpected, 5);
            boost(failure, 3);
        } else if (region == RouteRegion::Whiterun) {
            boost(hostile, 3);
            boost(positive, 3);
        }

        const auto total = safe + hostile + unexpected + positive + failure;
        std::uniform_int_distribution<std::int32_t> categoryRoll(1, total);
        const auto result = categoryRoll(randomEngine);
        g_lastRoadEventRoll.store(result, std::memory_order_relaxed);
        g_lastRoadEventTriggered.store(true, std::memory_order_relaxed);

        auto boundary = safe;
        auto category = EventCategory::Safe;
        if (result > boundary) {
            boundary += hostile;
            category = result <= boundary ? EventCategory::Hostile : EventCategory::Unexpected;
            if (result > boundary) {
                boundary += unexpected;
                category = result <= boundary ? EventCategory::Unexpected : EventCategory::Positive;
                if (result > boundary) {
                    boundary += positive;
                    category = result <= boundary ? EventCategory::Positive : EventCategory::Failure;
                }
            }
        }

        const auto playerLevel = player ? static_cast<std::int32_t>(player->GetLevel()) : 1;
        std::vector<std::pair<RoadEvent, std::int32_t>> candidates;
        switch (category) {
        case EventCategory::Safe:
            candidates = { { RoadEvent::SafeJourney, 1 } };
            break;
        case EventCategory::Hostile:
            if (!g_travelCostConfig.hostileEncountersEnabled && !g_travelCostConfig.eventTestMode) {
                candidates = { { RoadEvent::SafeJourney, 1 } };
                break;
            }
            candidates = {
                { RoadEvent::BanditToll, region == RouteRegion::Whiterun ? 5 : 3 },
                { RoadEvent::RoadThief, region == RouteRegion::Whiterun ? 3 : 2 },
                { RoadEvent::WolfEscort, region == RouteRegion::Falkreath || region == RouteRegion::Rift ? 5 : 2 },
                { RoadEvent::WerewolfHunt, night || region == RouteRegion::Falkreath ? 3 : 1 },
                { RoadEvent::NightVampireAttack, night ? 3 : 0 },
                { RoadEvent::CivilWarRemnants, 2 },
                { RoadEvent::RescueCaravan, 2 },
                { RoadEvent::ThalmorPatrol, region == RouteRegion::Whiterun || region == RouteRegion::Other ? 2 : 1 },
                { RoadEvent::NecromancerRitual, night ? 3 : 1 },
                { RoadEvent::BeastAmbush, region == RouteRegion::Winterhold || region == RouteRegion::Whiterun ? 3 : 1 },
                { RoadEvent::DragonAmbush, playerLevel >= 15 ? 1 : 0 },
                { RoadEvent::RescueFamily, 2 }
            };
            break;
        case EventCategory::Unexpected:
            candidates = {
                { RoadEvent::StormShelter, badWeather || region == RouteRegion::Winterhold ? 5 : 1 },
                { RoadEvent::LostSupplies, 2 },
                { RoadEvent::ExploreSite, 2 },
                { RoadEvent::TravelingMerchant, region == RouteRegion::Whiterun ? 3 : 1 },
                { RoadEvent::WreckedWagon, 2 },
                { RoadEvent::StolenPurse, 1 },
                { RoadEvent::SkoomaSmuggler, 2 }
            };
            break;
        case EventCategory::Positive:
            candidates = {
                { RoadEvent::FriendlyGuide, 3 },
                { RoadEvent::HiddenCache, 3 },
                { RoadEvent::KindTraveler, region == RouteRegion::Whiterun ? 4 : 3 },
                { RoadEvent::StrayHound, 2 },
                { RoadEvent::TravelingBard, 2 }
            };
            break;
        case EventCategory::Failure:
            candidates = { { RoadEvent::TravelFailure, 1 } };
            break;
        }

        const auto event = PickWeightedEvent(candidates, randomEngine);
        g_lastRoadEventType.store(static_cast<std::int32_t>(event), std::memory_order_relaxed);
        if (a_targetFormID != 0) {
            g_lockedDestinationFormID.store(a_targetFormID, std::memory_order_relaxed);
            g_lockedRoadEvent.store(static_cast<std::int32_t>(event), std::memory_order_relaxed);
        }
        logger::info("Travel outcome weights: safe={}, hostile={}, unexpected={}, positive={}, failure={}; selected={}.",
                     safe, hostile, unexpected, positive, failure, RoadEventName(event));
        return event;
    }

    bool QueueRoadEvent(RE::FastTravelConfirmCallback* a_original, std::int32_t a_fare, RoadEvent a_event);

    void LoseTravelSupplies(RE::PlayerCharacter* a_player, bool a_forceMiscLoss)
    {
        if (!a_player) {
            return;
        }
        static thread_local std::mt19937 randomEngine{ std::random_device{}() };
        std::bernoulli_distribution loseGold(0.65);
        std::bernoulli_distribution loseMisc(0.65);

        auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F);
        const auto hasGold = gold && a_player->GetItemCount(gold) > 0;
        bool lostGold{};
        const auto removeGold = [&]() {
            if (!hasGold) return false;
            std::uniform_int_distribution<std::int32_t> amount(5, 25);
            const auto before = a_player->GetItemCount(gold);
            const auto count = (std::min)(amount(randomEngine), before);
            a_player->RemoveItem(gold, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            const auto lost = before - a_player->GetItemCount(gold);
            if (lost > 0) {
                const auto notification = std::vformat(
                    FTTT::Localized(g_travelCostConfig, "Lost {} gold with your supplies.", "Erzaklarla birlikte {} altÄ±n kaybettin."),
                    std::make_format_args(lost));
                RE::DebugNotification(notification.c_str());
                return true;
            }
            return false;
        };
        if (hasGold && loseGold(randomEngine)) {
            lostGold = removeGold();
        }

        struct MiscLossCandidate
        {
            RE::TESBoundObject* item{};
            std::int32_t count{};
            std::string name;
        };
        std::vector<MiscLossCandidate> candidates;
        auto inventory = a_player->GetInventory();
        for (auto& [item, itemData] : inventory) {
            const auto count = itemData.first;
            auto* entry = itemData.second.get();
            if (!item || count <= 0 || !entry || item->IsGold() || !item->Is(RE::FormType::Misc) ||
                entry->IsQuestObject() || entry->IsWorn() || entry->IsFavorited()) {
                continue;
            }
            const char* displayName = entry->GetDisplayName();
            if (!displayName || displayName[0] == '\0') {
                displayName = item->GetName();
            }
            candidates.push_back({ item, count, displayName && displayName[0] != '\0' ? displayName : "misc item" });
        }

        auto loseAnItem = !candidates.empty() && (a_forceMiscLoss || loseMisc(randomEngine));
        if (!lostGold && !loseAnItem) {
            loseAnItem = !candidates.empty();
            if (!loseAnItem) {
                (void)removeGold();
            }
        }
        if (loseAnItem) {
            std::uniform_int_distribution<std::size_t> choose(0, candidates.size() - 1);
            auto& candidate = candidates[choose(randomEngine)];
            std::uniform_int_distribution<std::int32_t> amount(1, (std::min)(2, candidate.count));
            const auto requested = amount(randomEngine);
            const auto before = a_player->GetItemCount(candidate.item);
            a_player->RemoveItem(candidate.item, requested, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            const auto lost = before - a_player->GetItemCount(candidate.item);
            if (lost > 0) {
                const auto notification = std::vformat(
                    FTTT::Localized(g_travelCostConfig, "Lost {} x{} with your supplies.", "Erzaklarla birlikte {} x{} kaybettin."),
                    std::make_format_args(candidate.name, lost));
                RE::DebugNotification(notification.c_str());
            }
        }
    }

    void CommitTravel(RE::BSTSmartPointer<RE::FastTravelConfirmCallback> a_original,
                      std::int32_t a_fare,
                      std::int32_t a_eventCost,
                      std::int32_t a_goldReward = 0,
                      std::int32_t a_potionDelta = 0,
                      SpawnEncounter a_spawnEncounter = SpawnEncounter::None,
                      std::int32_t a_goldRefund = 0,
                      RE::ObjectRefHandle a_checkpoint = {},
                      std::int32_t a_arrivalEvent = -1)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F);
        const auto totalCost = static_cast<std::int64_t>(a_fare) + a_eventCost;
        if (!player || !gold || totalCost > (std::numeric_limits<std::int32_t>::max)() ||
            player->GetItemCount(gold) < totalCost) {
            SetCostDecision(CostDecision::PaymentFailed);
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "You do not have enough gold for this journey.", "Bu yolculuk iÃ§in yeterli altÄ±nÄ±n yok."));
            ContinueVanillaTravel(std::move(a_original), Message::kUnk0);
            return;
        }

        const auto charge = static_cast<std::int32_t>(totalCost);
        if (charge > 0) {
            const auto goldBefore = player->GetItemCount(gold);
            player->RemoveItem(gold, charge, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            const auto goldAfter = player->GetItemCount(gold);
            if (goldBefore - goldAfter != charge) {
                if (goldAfter < goldBefore) {
                    player->AddObjectToContainer(gold, nullptr, goldBefore - goldAfter, nullptr);
                }
                SetCostDecision(CostDecision::PaymentFailed);
                RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "The travel fare could not be collected; travel cancelled.", "Seyahat Ã¼creti alÄ±namadÄ±; yolculuk iptal edildi."));
                ContinueVanillaTravel(std::move(a_original), Message::kUnk0);
                return;
            }
        }
        if (a_goldReward > 0) {
            player->AddObjectToContainer(gold, nullptr, a_goldReward, nullptr);
        }
        if (a_goldRefund > 0) {
            player->AddObjectToContainer(gold, nullptr, a_goldRefund, nullptr);
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                "The route was blocked; half of your travel fare was refunded.",
                "Yol kapalÄ± olduÄŸu iÃ§in seyahat Ã¼cretinin yarÄ±sÄ± iade edildi."));
        }
        if (a_potionDelta != 0) {
            if (a_potionDelta > 0) {
                if (auto* potion = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003EADD)) {
                    player->AddObjectToContainer(potion, nullptr, a_potionDelta, nullptr);
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "You received a healing potion.", "Bir iyileÅŸtirme iksiri aldÄ±n."));
                }
            } else {
                LoseTravelSupplies(player);
            }
        }
        if (a_checkpoint) {
            if (auto checkpointReference = a_checkpoint.get(); checkpointReference) {
                if (auto* checkpoint = checkpointReference.get()) {
                    g_recentRouteStopIDs.push_back(checkpoint->GetFormID());
                    if (g_recentRouteStopIDs.size() > 24) {
                        g_recentRouteStopIDs.erase(g_recentRouteStopIDs.begin());
                    }
                }
            }
        }
        if (a_spawnEncounter != SpawnEncounter::None) {
            g_lastEncounterSpawnCount.store(-1, std::memory_order_relaxed);
            // Heavily modded load orders can take longer than 30 seconds to
            // attach the destination cell. Keep the pending scene alive for
            // five minutes so the arrival sink does not silently discard it.
            g_pendingSpawnDeadlineMs.store(SteadyMilliseconds() + 300000, std::memory_order_relaxed);
            g_pendingArrivalEvent.store(a_arrivalEvent, std::memory_order_relaxed);
            g_pendingSpawnEncounter.store(static_cast<std::int32_t>(a_spawnEncounter), std::memory_order_relaxed);
        }
        if (a_checkpoint && a_original && a_original->mapMenu && a_arrivalEvent != static_cast<std::int32_t>(RoadEvent::RescueCaravan)) {
            const auto dest = a_original->mapMenu->GetRuntimeData().mapMarker;
            if (dest) {
                g_resumeTravelCallback = a_original;
                g_resumeDestination = dest;
            }
        }
        g_lockedDestinationFormID.store(0, std::memory_order_relaxed);
        g_lockedRoadEvent.store(-1, std::memory_order_relaxed);
        SetCostDecision(CostDecision::FarePaid);
        logger::info("Fast Travel completed fare transaction: base={} gold, event cost={} gold, event reward={} gold, total={} gold.", a_fare, a_eventCost, a_goldReward, charge);
        ContinueVanillaTravel(std::move(a_original), Message::kUnk1, a_checkpoint);
    }

    class RoadEventCallback final : public RE::IMessageBoxCallback
    {
    public:
        RoadEventCallback(RE::FastTravelConfirmCallback* a_original, std::int32_t a_fare, RoadEvent a_event,
                          RE::ObjectRefHandle a_checkpoint, RE::ObjectRefHandle a_destination) :
            original_(a_original), fare_(a_fare), event_(a_event), checkpoint_(a_checkpoint), destination_(a_destination)
        {}

        void Run(Message a_message) override
        {
            if (resolved_) {
                return;
            }
            resolved_ = true;
            const auto choice = static_cast<std::int32_t>(a_message);
            if (choice == 3) {
                if (event_ == RoadEvent::RoadThief) {
                    SetRoadThiefQuestStage(40);
                }
                RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                    "You talked your way past without paying.",
                    "Ä°kna ederek Ã¼cret Ã¶demeden geÃ§tin."));
                CommitTravel(original_, fare_, 0);
                return;
            }
            if (choice == 2) {
                if (event_ == RoadEvent::LostSupplies) {
                    CommitTravel(original_, fare_, 0, 0, -1);
                    return;
                }
                if (event_ == RoadEvent::FriendlyGuide || event_ == RoadEvent::HiddenCache ||
                    event_ == RoadEvent::KindTraveler || event_ == RoadEvent::SkoomaSmuggler ||
                    event_ == RoadEvent::StrayHound || event_ == RoadEvent::TravelingBard) {
                    CommitTravel(original_, fare_, 0);
                    return;
                }
                if (event_ == RoadEvent::RoadThief) {
                    SetRoadThiefQuestStage(50);
                }
                SetCostDecision(CostDecision::Cancelled);
                logger::info("Player cancelled/turned back at road event {}; travel cancelled without charge.", RoadEventName(event_));
                ContinueVanillaTravel(original_, Message::kUnk0);
                return;
            }
            if (choice != 0) {
                if (event_ == RoadEvent::StormShelter) {
                    if (checkpoint_) {
                        SetEventQuestStage(0x80Bu, 10, -1, 10);
                        CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::ShelterCamp, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    } else {
                        SetCostDecision(CostDecision::Cancelled);
                        ContinueVanillaTravel(original_, Message::kUnk0);
                    }
                    return;
                }
                if (event_ == RoadEvent::LostSupplies) {
                    if (checkpoint_) {
                        SetEventQuestStage(0x80Cu, 10, -1, 10);
                        CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::LostBag, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    } else {
                        CommitTravel(original_, fare_, 0, 0, -1);
                    }
                    return;
                }
                if (event_ == RoadEvent::StolenPurse) {
                    if (checkpoint_) {
                        SetEventQuestStage(0x80Du, 10, -1, 10);
                        CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::BridgeThief, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    } else {
                        SetCostDecision(CostDecision::Cancelled);
                        ContinueVanillaTravel(original_, Message::kUnk0);
                    }
                    return;
                }
                if (event_ == RoadEvent::FriendlyGuide) {
                    if (checkpoint_) {
                        SetEventQuestStage(0x80Eu, 10, -1, 10);
                        CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::FriendlyGuideNPC, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    } else {
                        CommitTravel(original_, fare_, 0);
                    }
                    return;
                }
                if (event_ == RoadEvent::HiddenCache) {
                    CommitTravel(original_, fare_, 0, 25);
                    return;
                }
                if (event_ == RoadEvent::KindTraveler) {
                    if (checkpoint_) {
                        SetEventQuestStage(0x810u, 10, -1, 10);
                        CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::KindTravelerNPC, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    } else {
                        CommitTravel(original_, fare_, 0);
                    }
                    return;
                }
                if (event_ == RoadEvent::CivilWarRemnants) {
                    if ((g_travelCostConfig.hostileEncountersEnabled || g_travelCostConfig.eventTestMode) && checkpoint_) {
                        SetEventQuestStage(0x806u, 10, -1, 10);
                        CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::CivilWar, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    } else {
                        CommitTravel(original_, fare_, 0);
                    }
                    return;
                }
                if (event_ == RoadEvent::TravelFailure) {
                    SetCostDecision(CostDecision::Cancelled);
                    ContinueVanillaTravel(original_, Message::kUnk0);
                    return;
                }
                if (event_ == RoadEvent::ExploreSite || event_ == RoadEvent::TravelingMerchant ||
                    event_ == RoadEvent::WreckedWagon || event_ == RoadEvent::RescueCaravan ||
                    event_ == RoadEvent::SkoomaSmuggler || event_ == RoadEvent::StrayHound ||
                    event_ == RoadEvent::TravelingBard || event_ == RoadEvent::RescueFamily) {
                    CommitTravel(original_, fare_, 0);
                    return;
                }
                const auto combatChoice = event_ == RoadEvent::BanditToll ||
                                          event_ == RoadEvent::RoadThief ||
                                          event_ == RoadEvent::WolfEscort ||
                                          event_ == RoadEvent::WerewolfHunt ||
                                          event_ == RoadEvent::NightVampireAttack ||
                                          event_ == RoadEvent::ThalmorPatrol ||
                                          event_ == RoadEvent::NecromancerRitual ||
                                          event_ == RoadEvent::BeastAmbush ||
                                          event_ == RoadEvent::DragonAmbush;
                if ((g_travelCostConfig.hostileEncountersEnabled || g_travelCostConfig.eventTestMode) && combatChoice) {
                    if (!checkpoint_) {
                        if (event_ == RoadEvent::RoadThief) {
                            SetRoadThiefQuestStage(50);
                        }
                        RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                            "No safe route stop was found; travel continues to your selected destination without an encounter.",
                            "GÃ¼venli bir yol duraÄŸÄ± bulunamadÄ±; karÅŸÄ±laÅŸma olmadan seÃ§tiÄŸin hedefe devam ediliyor."));
                        CommitTravel(original_, fare_, 0);
                        return;
                    }
                    if (event_ == RoadEvent::RoadThief) {
                        SetRoadThiefQuestStage(20);
                        SetRoadThiefObjective(20, true);
                    } else if (event_ == RoadEvent::BanditToll) {
                        SetEventQuestStage(0x802u, 10, -1, 10);
                    } else if (event_ == RoadEvent::WolfEscort) {
                        SetEventQuestStage(0x803u, 10, -1, 10);
                    } else if (event_ == RoadEvent::WerewolfHunt) {
                        SetEventQuestStage(0x804u, 10, -1, 10);
                    } else if (event_ == RoadEvent::NightVampireAttack) {
                        SetEventQuestStage(0x805u, 10, -1, 10);
                    } else if (event_ == RoadEvent::ThalmorPatrol) {
                        SetEventQuestStage(0x811u, 10, -1, 10);
                    } else if (event_ == RoadEvent::NecromancerRitual) {
                        SetEventQuestStage(0x812u, 10, -1, 10);
                    } else if (event_ == RoadEvent::BeastAmbush) {
                        SetEventQuestStage(0x813u, 10, -1, 10);
                    } else if (event_ == RoadEvent::DragonAmbush) {
                        SetEventQuestStage(0x814u, 10, -1, 10);
                    }
                    const auto region = GetRouteRegion();
                    const auto encounter = event_ == RoadEvent::BanditToll ? SpawnEncounter::Bandits :
                                           event_ == RoadEvent::RoadThief ? SpawnEncounter::Thief :
                                           event_ == RoadEvent::WolfEscort ? SpawnEncounter::Wolves :
                                           event_ == RoadEvent::WerewolfHunt ? SpawnEncounter::Werewolf :
                                           event_ == RoadEvent::ThalmorPatrol ? SpawnEncounter::Thalmor :
                                           event_ == RoadEvent::NecromancerRitual ? SpawnEncounter::Necromancers :
                                           event_ == RoadEvent::BeastAmbush ? (region == RouteRegion::Winterhold ? SpawnEncounter::FrostTroll : SpawnEncounter::SabreCat) :
                                           event_ == RoadEvent::DragonAmbush ? SpawnEncounter::Dragon :
                                           SpawnEncounter::Vampires;
                    CommitTravel(original_, fare_, 0, 0, 0, encounter, 0, checkpoint_, static_cast<std::int32_t>(event_));
                    return;
                }
                SetCostDecision(CostDecision::Cancelled);
                logger::info("Player declined road event {}; travel cancelled without charge.", RoadEventName(event_));
                ContinueVanillaTravel(original_, Message::kUnk0);
                return;
            }

            switch (event_) {
            case RoadEvent::BanditToll: CommitTravel(original_, fare_, EventPrice(25)); break;
            case RoadEvent::FriendlyGuide: CommitTravel(original_, fare_, 0, 15); break;
            case RoadEvent::StormShelter: CommitTravel(original_, fare_, EventPrice(10)); break;
            case RoadEvent::LostSupplies: CommitTravel(original_, fare_, EventPrice(10)); break;
            case RoadEvent::WolfEscort: CommitTravel(original_, fare_, EventPrice(20)); break;
            case RoadEvent::TravelingMerchant:
                if (checkpoint_) {
                    SetEventQuestStage(0x809u, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::Alchemist, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, EventPrice(15), 0, 1);
                }
                break;
            case RoadEvent::WreckedWagon:
                if (checkpoint_) {
                    SetEventQuestStage(0x80Au, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::WagonCache, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0, 0, 1);
                }
                break;
            case RoadEvent::StolenPurse: CommitTravel(original_, fare_, EventPrice(10)); break;
            case RoadEvent::RoadThief:
                SetRoadThiefQuestStage(40);
                CommitTravel(original_, fare_, EventPrice(20));
                break;
            case RoadEvent::WerewolfHunt: CommitTravel(original_, fare_, EventPrice(20)); break;
            case RoadEvent::NightVampireAttack: CommitTravel(original_, fare_, EventPrice(25)); break;
            case RoadEvent::CivilWarRemnants: CommitTravel(original_, fare_, 0); break;
            case RoadEvent::HiddenCache:
                if (checkpoint_) {
                    SetEventQuestStage(0x80Fu, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::HiddenCacheChest, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0, 25);
                }
                break;
            case RoadEvent::KindTraveler: CommitTravel(original_, fare_, 0, 0, 1); break;
            case RoadEvent::RescueCaravan:
                if (checkpoint_ && destination_) {
                    g_caravanTravelCallback = original_;
                    g_caravanDestination = destination_;
                    g_caravanMidpoint = checkpoint_;
                    g_caravanState.store(CaravanState::TravelingToScene, std::memory_order_relaxed);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::CaravanSurvivors, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    RE::DebugNotification(FTTT::Localized(g_travelCostConfig,
                        "No safe route stop was found; the caravan encounter was skipped.",
                        "GÃ¼venli bir yol duraÄŸÄ± bulunamadÄ±; kervan karÅŸÄ±laÅŸmasÄ± atlandÄ±."));
                    CommitTravel(original_, fare_, 0);
                }
                break;
            case RoadEvent::TravelFailure:
                if (checkpoint_) {
                    g_pendingArrivalQuestFormID.store(0x808u, std::memory_order_relaxed);
                    SetEventQuestStage(0x808u, 10, -1, 10);
                }
                CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::None, fare_ / 2, checkpoint_);
                break;
            case RoadEvent::ThalmorPatrol:
                CommitTravel(original_, fare_, IsPlayerHighElf() ? 0 : EventPrice(35));
                break;
            case RoadEvent::NecromancerRitual: CommitTravel(original_, fare_, EventPrice(15)); break;
            case RoadEvent::BeastAmbush: CommitTravel(original_, fare_, EventPrice(20)); break;
            case RoadEvent::DragonAmbush: CommitTravel(original_, fare_, EventPrice(25)); break;
            case RoadEvent::SkoomaSmuggler:
                if (checkpoint_) {
                    SetEventQuestStage(0x815u, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::SmugglerNPC, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0);
                }
                break;
            case RoadEvent::StrayHound:
                if (checkpoint_) {
                    SetEventQuestStage(0x816u, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::HoundAndChest, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0, 25);
                }
                break;
            case RoadEvent::TravelingBard:
                if (checkpoint_) {
                    SetEventQuestStage(0x817u, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::BardNPC, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0);
                }
                break;
            case RoadEvent::RescueFamily:
                if (checkpoint_) {
                    SetEventQuestStage(0x818u, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::FamilyAndBandits, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0);
                }
                break;
        case RoadEvent::SafeJourney: CommitTravel(original_, fare_, 0); break;
            case RoadEvent::ExploreSite:
                if (checkpoint_) {
                    SetEventQuestStage(0x807u, 10, -1, 10);
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::DiscoveryChest, 0, checkpoint_, static_cast<std::int32_t>(event_));
                } else {
                    CommitTravel(original_, fare_, 0, 0, 0, SpawnEncounter::None, 0, checkpoint_);
                }
                break;
            case RoadEvent::Count:
                SetCostDecision(CostDecision::Cancelled);
                ContinueVanillaTravel(original_, Message::kUnk0);
                break;
            }
        }

    private:
        RE::BSTSmartPointer<RE::FastTravelConfirmCallback> original_;
        std::int32_t fare_{};
        RoadEvent event_{};
        RE::ObjectRefHandle checkpoint_{};
        RE::ObjectRefHandle destination_{};
        bool resolved_{};
    };

    bool QueueRoadEvent(RE::FastTravelConfirmCallback* a_original, std::int32_t a_fare, RoadEvent a_event)
    {
        if (a_event == RoadEvent::NightVampireAttack && !IsNightTime() && !g_travelCostConfig.eventTestMode) {
            logger::info("Night vampire event skipped because it is not nighttime.");
            return false;
        }
        const auto combatEvent = a_event == RoadEvent::BanditToll || a_event == RoadEvent::WolfEscort ||
                                 a_event == RoadEvent::RoadThief ||
                                 a_event == RoadEvent::WerewolfHunt || a_event == RoadEvent::NightVampireAttack ||
                                 a_event == RoadEvent::CivilWarRemnants || a_event == RoadEvent::RescueCaravan ||
                                 a_event == RoadEvent::ThalmorPatrol || a_event == RoadEvent::NecromancerRitual ||
                                 a_event == RoadEvent::BeastAmbush || a_event == RoadEvent::DragonAmbush;
        if (combatEvent && !g_travelCostConfig.hostileEncountersEnabled && !g_travelCostConfig.eventTestMode) {
            return false;
        }
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ?
                            factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) :
                            nullptr;
        auto* tasks = SKSE::GetTaskInterface();
        if (!factory || !tasks) {
            return false;
        }
        auto* messageData = factory->Create();
        if (!messageData) {
            return false;
        }

        std::string body;
        std::string firstButton;
        std::string secondButton;
        std::string thirdButton;
        std::string fourthButton;
        const bool canPersuade = GetPlayerSpeechLevel() >= 35;
        const auto checkpoint = FindMidRouteMarker(a_original, a_event);
        const auto destination = a_original && a_original->mapMenu ? a_original->mapMenu->GetRuntimeData().mapMarker : RE::ObjectRefHandle{};
        if (a_event == RoadEvent::TravelFailure && !checkpoint && !g_travelCostConfig.eventTestMode) {
            return false;
        }
        if (a_event == RoadEvent::RoadThief) {
            tasks->AddTask([] { SetRoadThiefQuestStage(10); });
        }
        const auto banditPrice = EventPrice(25);
        const auto shelterPrice = EventPrice(10);
        const auto suppliesPrice = EventPrice(10);
        const auto rangerPrice = EventPrice(20);
        const auto merchantPrice = EventPrice(15);
        const auto bridgePrice = EventPrice(10);
        const auto thiefPrice = EventPrice(20);
        const auto werewolfPrice = EventPrice(20);
        const auto vampirePrice = EventPrice(25);
        const auto encounterChoice = checkpoint ?
            FTTT::Localized(g_travelCostConfig, "Fight; stop at a hidden route stop", "SavaÅŸ; gizli yol duraÄŸÄ±nda dur") :
            FTTT::Localized(g_travelCostConfig, "No safe route stop; continue without an encounter", "GÃ¼venli yol duraÄŸÄ± yok; karÅŸÄ±laÅŸma olmadan devam et");
        switch (a_event) {
        case RoadEvent::BanditToll:
            body = FormatPriceText(
                "A rain-soaked courier blocks the road beneath a black banner. The riders demand {} gold and warn that the next crossing is watched.",
                "YaÄŸmura bulanmÄ±ÅŸ bir kurye, kara sancaklÄ± atlÄ±larla yolunu kesiyor. AtlÄ±lar {} altÄ±n geÃ§iÅŸ Ã¼creti istiyor ve ilerideki geÃ§idin gÃ¶zetlendiÄŸi konusunda uyarÄ±yor.", banditPrice);
            firstButton = FormatPriceText("Pay {} gold and continue", "{} altÄ±n Ã¶de ve devam et", banditPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                g_travelCostConfig.hostileEncountersEnabled ? encounterChoice : "Turn back",
                g_travelCostConfig.hostileEncountersEnabled ? encounterChoice : "Geri dÃ¶n");
            if (g_travelCostConfig.hostileEncountersEnabled) {
                thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
                if (canPersuade) {
                    fourthButton = FTTT::Localized(g_travelCostConfig, "[Speech 35+] Persuade for free passage", "[Hitabet 35+] Ä°kna et ve Ã¼cretsiz geÃ§");
                }
            }
            break;
        case RoadEvent::FriendlyGuide:
            body = FTTT::Localized(g_travelCostConfig,
                "A weary pilgrim recognizes your route and offers a small purse with a safe shortcut, or invites you to meet at a roadside stop.",
                "Yorgun bir hacÄ± gideceÄŸin yolu tanÄ±yor; sana 15 altÄ±nlÄ±k bir kese uzatÄ±yor ya da ara noktada buluÅŸmayÄ± teklif ediyor.");
            firstButton = FTTT::Localized(g_travelCostConfig, "Accept 15 gold and continue", "15 altÄ±nÄ± al ve devam et");
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Meet guide at roadside stop" : "Continue without stopping",
                checkpoint ? "Rehberle ara noktada buluÅŸ" : "Durmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Decline and continue", "Reddet ve devam et");
            break;
        case RoadEvent::StormShelter:
            body = FormatPriceText(
                "A sudden mountain squall closes the exposed pass. A nearby shelter asks {} gold, or you can seek out a roadside camp.",
                "DaÄŸdaki ani fÄ±rtÄ±na aÃ§Ä±k geÃ§idi kapatÄ±yor. YakÄ±ndaki barÄ±nak {} altÄ±n istiyor; istersen ara noktadaki kamp barÄ±naÄŸÄ±na da sÄ±ÄŸÄ±nabilirsin.", shelterPrice);
            firstButton = FormatPriceText("Pay {} gold and continue", "{} altÄ±n Ã¶de ve devam et", shelterPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Take shelter at roadside camp" : "Turn back",
                checkpoint ? "Ara noktadaki barÄ±naÄŸa sÄ±ÄŸÄ±n" : "Geri dÃ¶n");
            if (checkpoint) {
                thirdButton = FTTT::Localized(g_travelCostConfig, "Cancel journey", "YolculuÄŸu iptal et");
            }
            break;
        case RoadEvent::LostSupplies:
            body = FormatPriceText(
                "The storm tears open your pack. Replace the lost provisions for {} gold, search for your dropped bag at the roadside stop, or risk continuing without supplies.",
                "FÄ±rtÄ±na Ã§antanÄ± yÄ±rtÄ±p erzaklarÄ±nÄ± daÄŸÄ±tÄ±yor. {} altÄ±na erzaklarÄ± yenileyebilir, ara noktada dÃ¼ÅŸen Ã§antayÄ± arayabilir ya da erzaksÄ±z devam edebilirsin.", suppliesPrice);
            firstButton = FormatPriceText("Replace supplies ({} gold)", "ErzaklarÄ± yenile ({} altÄ±n)", suppliesPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Search for dropped bag at stop" : "Continue without supplies",
                checkpoint ? "Ara noktada dÃ¼ÅŸen Ã§antayÄ± ara" : "ErzaksÄ±z devam et");
            if (checkpoint) {
                thirdButton = FTTT::Localized(g_travelCostConfig, "Continue without supplies", "ErzaksÄ±z devam et");
            }
            break;
        case RoadEvent::WolfEscort:
            body = FormatPriceText(
                "A ranger warns that a wolf pack has taken the narrow pass. Pay {} gold for an escort, fight the pack, or turn back.",
                "Bir izci, kurt sÃ¼rÃ¼sÃ¼nÃ¼n dar geÃ§idi tuttuÄŸunu sÃ¶ylÃ¼yor. {} altÄ±n verip izci tutabilir, kurtlarla savaÅŸabilir ya da geri dÃ¶nebilirsin.", rangerPrice);
            firstButton = FormatPriceText("Hire the ranger ({} gold)", "Ä°zciyi tut ({} altÄ±n)", rangerPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                g_travelCostConfig.hostileEncountersEnabled ? encounterChoice : "Turn back",
                g_travelCostConfig.hostileEncountersEnabled ? encounterChoice : "Geri dÃ¶n");
            if (g_travelCostConfig.hostileEncountersEnabled) {
                thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
                if (canPersuade) {
                    fourthButton = FTTT::Localized(g_travelCostConfig, "[Speech 35+] Persuade for free passage", "[Hitabet 35+] Ä°kna et ve Ã¼cretsiz geÃ§");
                }
            }
            break;
        case RoadEvent::ExploreSite:
            if (!checkpoint && !g_travelCostConfig.eventTestMode) {
                return false;
            }
            body = FTTT::Localized(g_travelCostConfig,
                "You spot an interesting place a short way off the route. Stop here and explore, or pass by and continue your journey?",
                "Yolun biraz ilerisinde keÅŸfedilmeye deÄŸer bir yer fark ediyorsun. Burada durup etrafÄ± keÅŸfetmek ister misin, yoksa geÃ§ip yolculuÄŸa devam mÄ± edersin?");
            firstButton = !checkpoint && g_travelCostConfig.eventTestMode ?
                FTTT::Localized(g_travelCostConfig, "Explore at destination (test mode)", "Test modunda hedefte keÅŸfet") :
                FTTT::Localized(g_travelCostConfig, "Stop and explore", "Dur ve keÅŸfet");
            secondButton = FTTT::Localized(g_travelCostConfig, "Pass by and continue", "GeÃ§ip devam et");
            break;
        case RoadEvent::TravelingMerchant:
            body = FormatPriceText("A traveling alchemist has one healing potion left and offers it for {} gold. Buy it or pass by?",
                "Gezgin bir simyacÄ±nÄ±n elinde son bir iyileÅŸtirme iksiri var; {} altÄ±na satmayÄ± teklif ediyor. SatÄ±n alacak mÄ±sÄ±n, yoksa geÃ§ip gidecek misin?", merchantPrice);
            firstButton = FormatPriceText("Buy a potion ({} gold)", "Ä°ksir al ({} altÄ±n)", merchantPrice);
            secondButton = FTTT::Localized(g_travelCostConfig, "Pass by", "GeÃ§ip git");
            break;
        case RoadEvent::WreckedWagon:
            body = FTTT::Localized(g_travelCostConfig,
                "A merchant's wagon lies overturned beside the road. Stop and inspect the wreck, or leave it untouched?",
                "Yol kenarÄ±nda bir tÃ¼ccar arabasÄ± devrilmiÅŸ. Durup devrilmiÅŸ arabayÄ± incelemek ister misin, yoksa yoluna mÄ± devam edeceksin?");
            firstButton = FTTT::Localized(g_travelCostConfig, "Inspect the wrecked wagon", "DevrilmiÅŸ arabayÄ± incele");
            secondButton = FTTT::Localized(g_travelCostConfig, "Leave it", "BÄ±rak");
            break;
        case RoadEvent::StolenPurse:
            body = FormatPriceText(
                "A bridge keeper says the toll purse was stolen and asks for {} gold, or you can hunt down the thief at a roadside stop.",
                "KÃ¶prÃ¼ bekÃ§isi geÃ§iÅŸ kesesinin Ã§alÄ±ndÄ±ÄŸÄ±nÄ± sÃ¶ylÃ¼yor. {} altÄ±n Ã¶deyebilir, ara noktada hÄ±rsÄ±zÄ± yakalayÄ±p keseyi alabilir ya da geri dÃ¶nebilirsin.", bridgePrice);
            firstButton = FormatPriceText("Pay {} gold", "{} altÄ±n Ã¶de", bridgePrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Hunt the thief at roadside stop" : "Turn back",
                checkpoint ? "Ara noktada hÄ±rsÄ±zÄ± yakala" : "Geri dÃ¶n");
            if (checkpoint) {
                thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
                if (canPersuade) {
                    fourthButton = FTTT::Localized(g_travelCostConfig, "[Speech 35+] Persuade for free passage", "[Hitabet 35+] Ä°kna et ve Ã¼cretsiz geÃ§");
                }
            }
            break;
        case RoadEvent::RoadThief:
            body = checkpoint ? FormatPriceText(
                "A lone highway thief steps from the brush and demands {} gold to let you pass.",
                "Yol kenarÄ±ndaki Ã§alÄ±lÄ±klardan yalnÄ±z bir hÄ±rsÄ±z Ã§Ä±kÄ±p geÃ§men iÃ§in {} altÄ±n istiyor.", thiefPrice) :
                FormatPriceText(
                "A lone highway thief demands {} gold. No safe route stop lies between you and your destination.",
                "YalnÄ±z bir yol hÄ±rsÄ±zÄ± {} altÄ±n istiyor. Seninle hedefin arasÄ±nda gÃ¼venli bir yol duraÄŸÄ± yok.", thiefPrice);
            firstButton = FormatPriceText("Pay {} gold", "{} altÄ±n Ã¶de", thiefPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Chase the thief; stop at the midpoint" : "Continue without an encounter",
                checkpoint ? "HÄ±rsÄ±zÄ± kovala; ara noktada dur" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            if (canPersuade) {
                fourthButton = FTTT::Localized(g_travelCostConfig, "[Speech 35+] Intimidate & pass free", "[Hitabet 35+] Korkut ve Ã¼cretsiz geÃ§");
            }
            break;
        case RoadEvent::WerewolfHunt:
            body = FormatPriceText("A hunter shows you huge tracks crossing the road. Pay {} gold for an escort, face the werewolf, or turn back.",
                "Bir avcÄ± yolun Ã¼zerinden geÃ§en iri izleri gÃ¶steriyor. {} altÄ±na avcÄ± tutabilir, kurt adamla yÃ¼zleÅŸebilir ya da geri dÃ¶nebilirsin.", werewolfPrice);
            firstButton = FormatPriceText("Hire the hunter ({} gold)", "AvcÄ±yÄ± tut ({} altÄ±n)", werewolfPrice);
            secondButton = FTTT::Localized(g_travelCostConfig, checkpoint ? "Face the werewolf at the midpoint" : "Continue without an encounter", checkpoint ? "Ara noktada kurt adamla yÃ¼zleÅŸ" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            break;
        case RoadEvent::NightVampireAttack:
            body = FormatPriceText("After dark, pale figures move between the trees. Pay {} gold for an escort, fight the vampires, or turn back.",
                "Hava karardÄ±ktan sonra aÄŸaÃ§larÄ±n arasÄ±nda solgun siluetler beliriyor. {} altÄ±na avcÄ± tutabilir, vampirlerle savaÅŸabilir ya da geri dÃ¶nebilirsin.", vampirePrice);
            firstButton = FormatPriceText("Hire the hunter ({} gold)", "AvcÄ±yÄ± tut ({} altÄ±n)", vampirePrice);
            secondButton = FTTT::Localized(g_travelCostConfig, checkpoint ? "Fight the vampires at the midpoint" : "Continue without an encounter", checkpoint ? "Ara noktada vampirlerle savaÅŸ" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            break;
        case RoadEvent::CivilWarRemnants:
            body = FTTT::Localized(g_travelCostConfig,
                "An Imperial patrol and Stormcloak stragglers clash beside the road. Ride past the battlefield, or stop and join the fight?",
                "Yol kenarÄ±nda bir Ä°mparatorluk devriyesiyle Stormcloak askerleri Ã§atÄ±ÅŸÄ±yor. SavaÅŸ alanÄ±nÄ± geÃ§ip yoluna devam mÄ± edeceksin, yoksa durup Ã§atÄ±ÅŸmaya mÄ± katÄ±lacaksÄ±n?");
            firstButton = FTTT::Localized(g_travelCostConfig, "Ride past", "Ã‡atÄ±ÅŸmayÄ± geÃ§");
            secondButton = FTTT::Localized(g_travelCostConfig, checkpoint ? "Join the fight at the midpoint" : "Continue without an encounter", checkpoint ? "Ara noktadaki savaÅŸa katÄ±l" : "KarÅŸÄ±laÅŸma olmadan devam et");
            break;
        case RoadEvent::HiddenCache:
            body = FTTT::Localized(g_travelCostConfig,
                "A traveler points out a hidden stash near a roadside milestone. Inspect the cache chest at the stop, take the loose 25 gold, or leave it?",
                "Bir yolcu yol kenarÄ±ndaki taÅŸÄ±n yakÄ±nÄ±nda gizli bir zula gÃ¶steriyor. Ara noktada sandÄ±ÄŸÄ± inceleyebilir, 25 altÄ±nÄ± hÄ±zlÄ±ca alabilir ya da bÄ±rakabilirsin.");
            firstButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Inspect cache chest at roadside stop" : "Take 25 gold",
                checkpoint ? "Ara noktada sandÄ±ÄŸÄ± incele" : "25 altÄ±nÄ± al");
            secondButton = FTTT::Localized(g_travelCostConfig, "Quickly take 25 gold", "HÄ±zlÄ±ca 25 altÄ±nÄ± al");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Leave it", "BÄ±rak");
            break;
        case RoadEvent::KindTraveler:
            body = FTTT::Localized(g_travelCostConfig,
                "A kind traveler offers a spare healing potion, or invites you to share rations at a roadside rest.",
                "YardÄ±msever bir yolcu sana yedek iyileÅŸtirme iksirini uzatÄ±yor ya da ara noktada mola verip erzak paylaÅŸmayÄ± teklif ediyor.");
            firstButton = FTTT::Localized(g_travelCostConfig, "Accept the potion and continue", "Ä°ksiri kabul et ve devam et");
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Rest with traveler at roadside stop" : "Continue",
                checkpoint ? "Ara noktada yolcuyla mola ver" : "Devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Decline", "Reddet");
            break;
        case RoadEvent::RescueCaravan:
            body = FTTT::Localized(g_travelCostConfig,
                "A robbed caravan was forced off the road. Help the survivors at a roadside stop, or keep to your route?",
                "Soyulan bir kervan yol kenarÄ±nda daÄŸÄ±lmÄ±ÅŸ. GÃ¼venli bir ara noktada kurtulanlara yardÄ±m mÄ± edeceksin, yoksa yoluna devam mÄ± edeceksin?");
            firstButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Help the survivors" : "No safe route stop; continue without the encounter",
                checkpoint ? "Kurtulanlara yardÄ±m et" : "GÃ¼venli ara nokta yok; karÅŸÄ±laÅŸma olmadan devam et");
            secondButton = FTTT::Localized(g_travelCostConfig, "Keep to the route", "Yoluna devam et");
            break;
        case RoadEvent::TravelFailure:
            body = !checkpoint && g_travelCostConfig.eventTestMode ?
                FTTT::Localized(g_travelCostConfig,
                    "The road ahead is blocked. This test run has no midpoint, so it will continue to the selected destination and refund half your fare. Proceed?",
                    "Ä°lerideki yol kapalÄ±. Bu test yolculuÄŸunda ara nokta yok; seÃ§ili hedefe devam edilecek ve Ã¼cretin yarÄ±sÄ± iade edilecek. Devam edilsin mi?") :
                FTTT::Localized(g_travelCostConfig,
                    "The road ahead is blocked by a washed-out bridge. Divert to a safe roadside stop and receive half your fare back, or cancel the journey?",
                    "Ä°lerideki kÃ¶prÃ¼ yÄ±kÄ±ldÄ±ÄŸÄ± iÃ§in yol kapalÄ±. GÃ¼venli ara noktaya sapÄ±p Ã¼cretinin yarÄ±sÄ±nÄ± geri alabilir ya da yolculuÄŸu iptal edebilirsin.");
            firstButton = !checkpoint && g_travelCostConfig.eventTestMode ?
                FTTT::Localized(g_travelCostConfig, "Continue to destination (half fare back)", "Hedefe devam et (Ã¼cretin yarÄ±sÄ± iade)") :
                FTTT::Localized(g_travelCostConfig, "Divert to safety (half fare back)", "GÃ¼venli noktaya sap (Ã¼cretin yarÄ±sÄ± iade)");
            secondButton = FTTT::Localized(g_travelCostConfig, "Cancel journey", "YolculuÄŸu iptal et");
            break;
        case RoadEvent::ThalmorPatrol: {
            const auto thalmorBribe = EventPrice(35);
            body = IsPlayerHighElf() ?
                FTTT::Localized(g_travelCostConfig,
                    "A Thalmor patrol stops travelers on the road. As an Altmer, they wave you through, or you can confront them.",
                    "Bir Thalmor devriyesi yolu kesmiÅŸ. YÃ¼ksek Elf olduÄŸun iÃ§in seni Ã¼cretsiz geÃ§irebilirler ya da onlarla yÃ¼zleÅŸebilirsin.") :
                FormatPriceText(
                    "A Thalmor Justiciar and soldiers block the road, demanding {} gold in 'inspection fees'. Pay, fight, or turn back?",
                    "Bir Thalmor Justiciar ve askerleri 'denetim Ã¼creti' olarak {} altÄ±n istiyor. Ã–deyecek misin, savaÅŸacak mÄ±sÄ±n, geri mi dÃ¶neceksin?", thalmorBribe);
            firstButton = IsPlayerHighElf() ?
                FTTT::Localized(g_travelCostConfig, "[High Elf] Pass freely", "[YÃ¼ksek Elf] Ãœcretsiz geÃ§") :
                FormatPriceText("Pay {} gold", "{} altÄ±n Ã¶de", thalmorBribe);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Fight the Thalmor at midpoint" : "Continue without an encounter",
                checkpoint ? "Ara noktada Thalmor ile savaÅŸ" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            if (canPersuade && !IsPlayerHighElf()) {
                fourthButton = FTTT::Localized(g_travelCostConfig, "[Speech 35+] Persuade patrol", "[Hitabet 35+] Devriyeyi ikna et");
            }
            break;
        }
        case RoadEvent::NecromancerRitual: {
            const auto detourPrice = EventPrice(15);
            body = FormatPriceText(
                "Eerie green light flickers off the roadâ€”a necromancer's ritual. Pay {} gold for a detour guide, disrupt the ritual, or turn back?",
                "Yolun kenarÄ±nda Ã¼rkÃ¼tÃ¼cÃ¼ yeÅŸil bir Ä±ÅŸÄ±k parlÄ±yorâ€”bir necromancer ayini. {} altÄ±na rehberle dolan, ayini boz ya da geri dÃ¶n?", detourPrice);
            firstButton = FormatPriceText("Take detour ({} gold)", "Dolanarak geÃ§ ({} altÄ±n)", detourPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Disrupt ritual at midpoint" : "Continue without an encounter",
                checkpoint ? "Ara noktada ayini boz" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            break;
        }
        case RoadEvent::BeastAmbush: {
            const auto scoutPrice = EventPrice(20);
            body = FormatPriceText(
                "Tracks of a deadly predator cross the pass. Pay {} gold for a tracker's safe path, hunt the beast, or turn back?",
                "GeÃ§itte Ã¶lÃ¼mcÃ¼l bir yÄ±rtÄ±cÄ±nÄ±n izleri var. {} altÄ±na izciyle gÃ¼venle geÃ§, yaratÄ±ÄŸÄ± avla ya da geri dÃ¶n?", scoutPrice);
            firstButton = FormatPriceText("Hire tracker ({} gold)", "Ä°zci tut ({} altÄ±n)", scoutPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Hunt the beast at midpoint" : "Continue without an encounter",
                checkpoint ? "Ara noktada yaratÄ±ÄŸÄ± avla" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            break;
        }
        case RoadEvent::DragonAmbush: {
            const auto coverPrice = EventPrice(25);
            body = FormatPriceText(
                "A dragon's shadow sweeps across the road! Pay {} gold to shelter with a supply wagon, face the dragon, or turn back?",
                "Yolun Ã¼zerine bir ejderhanÄ±n gÃ¶lgesi dÃ¼ÅŸÃ¼yor! {} altÄ±na bir kervanla saklan, ejderhayla savaÅŸ ya da geri dÃ¶n?", coverPrice);
            firstButton = FormatPriceText("Take cover ({} gold)", "Saklan ve bekle ({} altÄ±n)", coverPrice);
            secondButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Face the dragon at midpoint" : "Continue without an encounter",
                checkpoint ? "Ara noktada ejderhayla savaÅŸ" : "KarÅŸÄ±laÅŸma olmadan devam et");
            thirdButton = FTTT::Localized(g_travelCostConfig, "Turn back (cancel journey)", "Geri dÃ¶n (yolculuÄŸu iptal et)");
            break;
        }
        case RoadEvent::SkoomaSmuggler:
            body = FTTT::Localized(g_travelCostConfig,
                "A hooded smuggler signals you from a roadside thicket. Meet him at a stop to trade, or keep moving?",
                "KapÃ¼ÅŸonlu bir kaÃ§akÃ§Ä± yol kenarÄ±ndan iÅŸaret ediyor. Ara noktada buluÅŸup ticaret mi yapacaksÄ±n, yoluna mÄ± devam edeceksin?");
            firstButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Meet smuggler at roadside stop" : "Continue",
                checkpoint ? "Ara noktada kaÃ§akÃ§Ä±yla buluÅŸ" : "Devam et");
            secondButton = FTTT::Localized(g_travelCostConfig, "Ignore and continue", "GÃ¶rmezden gel ve devam et");
            break;
        case RoadEvent::StrayHound:
            body = FTTT::Localized(g_travelCostConfig,
                "A stray hound barks beside the road and trots toward the trees. Follow it at a roadside stop, or keep to your route?",
                "Yol kenarÄ±nda bir av kÃ¶peÄŸi havlayÄ±p aÄŸaÃ§lara doÄŸru koÅŸuyor. Ara noktada peÅŸinden mi gideceksin, yoluna mÄ± devam edeceksin?");
            firstButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Follow the hound at stop" : "Continue",
                checkpoint ? "Ara noktada kÃ¶peÄŸi takip et" : "Devam et");
            secondButton = FTTT::Localized(g_travelCostConfig, "Keep to the route", "Yoluna devam et");
            break;
        case RoadEvent::TravelingBard:
            body = FTTT::Localized(g_travelCostConfig,
                "You hear lute music drifting from a roadside camp. Stop to listen to the traveling bard, or pass by?",
                "Yol kenarÄ±ndaki bir kamptan lut sesi geliyor. Ara noktada durup gezgin ozanÄ± dinleyecek misin, geÃ§ip gidecek misin?");
            firstButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Stop and listen to the bard" : "Continue",
                checkpoint ? "Dur ve ozanÄ± dinle" : "Devam et");
            secondButton = FTTT::Localized(g_travelCostConfig, "Pass by", "GeÃ§ip git");
            break;
        case RoadEvent::RescueFamily:
            body = FTTT::Localized(g_travelCostConfig,
                "A traveler warns that bandits have taken a family—mother, father, and child—captive at a nearby stop. Rescue them?",
                "Bir yolcu, haydutların yakındaki bir durakta anne, baba ve çocuktan oluşan bir aileyi esir aldığını söylüyor. Onları kurtaracak mısın?");
            firstButton = FTTT::Localized(g_travelCostConfig,
                checkpoint ? "Rescue the family (fight 4 bandits)" : "Continue",
                checkpoint ? "Aileyi kurtar (4 haydutla savaş)" : "Devam et");
            secondButton = FTTT::Localized(g_travelCostConfig, "Keep to the route", "Yoluna devam et");
            break;
        case RoadEvent::SafeJourney:
            return false;
        case RoadEvent::Count:
            return false;
        }
        messageData->bodyText = body.c_str();
        messageData->callback = RE::make_smart<RoadEventCallback>(a_original, a_fare, a_event, checkpoint, destination);
        messageData->buttonText.clear();
        messageData->buttonText.push_back(firstButton.c_str());
        messageData->buttonText.push_back(secondButton.c_str());
        if (!thirdButton.empty()) {
            messageData->buttonText.push_back(thirdButton.c_str());
        }
        if (!fourthButton.empty()) {
            messageData->buttonText.push_back(fourthButton.c_str());
        }
        messageData->unk38 = 0;
        messageData->unk3C = -1;
        messageData->unk48 = 10;
        messageData->unk4C = 0;
        messageData->unk4D = 0;
        messageData->unk4E = 0;
        messageData->unk4F = 0;
        tasks->AddTask([messageData]() mutable {
            messageData->QueueMessage();
        });
        return true;
    }

    class CostConfirmationCallback final : public RE::IMessageBoxCallback
    {
    public:
        CostConfirmationCallback(RE::FastTravelConfirmCallback* a_original, std::int32_t a_cost, std::int32_t a_riskPercent) :
            original_(a_original), cost_(a_cost), riskPercent_(a_riskPercent)
        {}

        void Run(Message a_message) override
        {
            if (resolved_) {
                return;
            }
            resolved_ = true;
            g_lastFareDialogResult.store(static_cast<std::int32_t>(a_message), std::memory_order_relaxed);
            logger::info("Fare confirmation callback received button index {}.", static_cast<std::int32_t>(a_message));

            if (a_message != Message::kUnk0) {
                SetCostDecision(CostDecision::Cancelled);
                ContinueVanillaTravel(original_, Message::kUnk0);
                return;
            }

            if (g_travelCostConfig.travelEventsEnabled) {
                RE::FormID targetFormID = 0;
                if (original_ && original_->mapMenu) {
                    if (auto targetRef = original_->mapMenu->GetRuntimeData().mapMarker.get()) {
                        targetFormID = targetRef->GetFormID();
                    }
                }
                const auto event = SelectRoadEvent(g_travelCostConfig.eventTestMode, riskPercent_, targetFormID);
                logger::info("Travel outcome selected: {} (risk={}%, testMode={}).", RoadEventName(event), riskPercent_, g_travelCostConfig.eventTestMode);
                if (event == RoadEvent::SafeJourney) {
                    CommitTravel(original_, cost_, 0);
                    return;
                }
                if (QueueRoadEvent(original_.get(), cost_, event)) {
                    return;
                }
                g_lastRoadEventTriggered.store(false, std::memory_order_relaxed);
                logger::warn("Selected travel outcome was unavailable; continuing to the chosen destination.");
            } else if (!g_travelCostConfig.travelEventsEnabled) {
                g_lastRoadEventRoll.store(-1, std::memory_order_relaxed);
                g_lastRoadEventTriggered.store(false, std::memory_order_relaxed);
            }
            CommitTravel(original_, cost_, 0);
        }

    private:
        RE::BSTSmartPointer<RE::FastTravelConfirmCallback> original_;
        std::int32_t cost_{};
        std::int32_t riskPercent_{};
        bool resolved_{};
    };

    bool QueueCostConfirmation(RE::FastTravelConfirmCallback* a_original, const TravelQuote& a_quote)
    {
        auto* factoryManager = RE::MessageDataFactoryManager::GetSingleton();
        auto* interfaceStrings = RE::InterfaceStrings::GetSingleton();
        auto* factory = factoryManager && interfaceStrings ?
                            factoryManager->GetCreator<RE::MessageBoxData>(interfaceStrings->messageBoxData) :
                            nullptr;
        if (!factory) {
            SetCostDecision(CostDecision::ConfirmationUnavailable);
            return false;
        }

        auto* messageData = factory->Create();
        auto* tasks = SKSE::GetTaskInterface();
        if (!messageData || !tasks) {
            SetCostDecision(CostDecision::ConfirmationUnavailable);
            return false;
        }

        const auto distanceLine = a_quote.distanceKnown ?
                                      std::vformat(FTTT::Localized(g_travelCostConfig, "Distance: {:.0f} world units", "Mesafe: {:.0f} oyun birimi"),
                                          std::make_format_args(a_quote.distance)) :
                                      std::string(FTTT::Localized(g_travelCostConfig,
                                          "Distance unavailable for this modded/remote marker; base fare applies",
                                          "Bu modlu/uzak hedefin mesafesi hesaplanamadÄ±; taban Ã¼cret uygulanacak"));
        const auto body = g_travelCostConfig.riskPreviewEnabled ?
                              std::vformat(FTTT::Localized(g_travelCostConfig,
                                              "Travel to {}?\n{}\nCost: {} gold\nEstimated travel risk: {}%",
                                              "{} konumuna seyahat edilsin mi?\n{}\nÃœcret: {} altÄ±n\nTahmini seyahat riski: %{}"),
                                           std::make_format_args(a_quote.destination, distanceLine, a_quote.cost, a_quote.riskPercent)) :
                              std::vformat(FTTT::Localized(g_travelCostConfig,
                                              "Travel to {}?\n{}\nCost: {} gold",
                                              "{} konumuna seyahat edilsin mi?\n{}\nÃœcret: {} altÄ±n"),
                                           std::make_format_args(a_quote.destination, distanceLine, a_quote.cost));
        messageData->bodyText = body.c_str();
        messageData->callback = RE::make_smart<CostConfirmationCallback>(a_original, a_quote.cost, a_quote.riskPercent);
        messageData->buttonText.clear();
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Travel", "Seyahat et"));
        messageData->buttonText.push_back(FTTT::Localized(g_travelCostConfig, "Cancel", "Ä°ptal"));
        messageData->unk38 = 0;
        messageData->unk3C = -1;
        messageData->unk48 = 10;
        messageData->unk4C = 0;
        messageData->unk4D = 0;
        messageData->unk4E = 0;
        messageData->unk4F = 0;

        tasks->AddTask([messageData]() mutable {
            messageData->QueueMessage();
        });
        return true;
    }

    void RunHook(RE::FastTravelConfirmCallback* a_callback, Message a_message)
    {
        const auto requestId = g_requestId.fetch_add(1, std::memory_order_relaxed);
        g_lastCallbackResult.store(static_cast<std::uint32_t>(a_message), std::memory_order_relaxed);
        if (g_observerEnabled.load(std::memory_order_relaxed) && a_callback && a_callback->mapMenu) {
            logger::info("World-map Fast Travel confirmation callback observed (request={}, result={}, cursor=({}, {})).",
                         requestId, static_cast<std::uint32_t>(a_message), a_callback->cursorPosX, a_callback->cursorPosY);
        } else if (g_observerEnabled.load(std::memory_order_relaxed)) {
            logger::warn("Fast Travel confirmation callback had no valid MapMenu pointer (request={}, result={}).",
                         requestId, static_cast<std::uint32_t>(a_message));
        }

        // CommonLib's enum names these values kUnk0..2. Open-source SKSE
        // fast-travel hooks identify kUnk1 as Yes and kUnk0 as No.
        if (a_message == Message::kUnk1 && g_travelCostConfig.travelCostsEnabled) {
            g_lastQuotedFare.store(0, std::memory_order_relaxed);
            g_lastEstimatedRisk.store(-1, std::memory_order_relaxed);
            g_lastRoadEventRoll.store(-1, std::memory_order_relaxed);
            g_lastRoadEventTriggered.store(false, std::memory_order_relaxed);
            g_lastEncounterSpawnCount.store(-1, std::memory_order_relaxed);
            const auto quote = MakeQuote(a_callback);
            if (quote) {
                auto* player = RE::PlayerCharacter::GetSingleton();
                auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F);
                if (!player || !gold || player->GetItemCount(gold) < quote->cost) {
                    SetCostDecision(CostDecision::InsufficientGold);
            RE::DebugNotification(FTTT::Localized(g_travelCostConfig, "You do not have enough gold for this journey.", "Bu yolculuk iÃ§in yeterli altÄ±nÄ±n yok."));
                    g_originalRun(a_callback, Message::kUnk0);
                    return;
                }
                if (QueueCostConfirmation(a_callback, *quote)) {
                    SetCostDecision(CostDecision::ConfirmationOpened);
                    logger::info("Fast Travel quote prepared: distanceKnown={}, distance={:.0f} world units, cost={} gold.", quote->distanceKnown, quote->distance, quote->cost);
                    return;
                }
                logger::warn("Could not create the Fast Travel cost confirmation; allowing vanilla travel without a fare.");
            } else {
                logger::warn("Could not validate the Fast Travel destination worldspace; allowing vanilla travel without a fare.");
            }
        } else if (a_message == Message::kUnk1) {
            g_lastQuotedFare.store(0, std::memory_order_relaxed);
            SetCostDecision(CostDecision::CostsDisabled);
        }

        g_originalRun(a_callback, a_message);
    }
}

namespace FTTT
{
    bool InstallMapTravelHook()
    {
        RegisterRouteWaypoints();
        REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE___FastTravelConfirmCallback[0] };
        g_originalRun = reinterpret_cast<RunFunction>(vtable.write_vfunc(1, RunHook));
        if (!g_originalRun) {
            return false;
        }
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink(&g_containerCloseEventSink);
        }
        if (auto* eventSource = RE::ScriptEventSourceHolder::GetSingleton()) {
            eventSource->AddEventSink(&g_fastTravelEndEventSink);
            eventSource->AddEventSink(&g_travelArrivalEventSink);
            eventSource->AddEventSink(&g_roadThiefDeathEventSink);
            eventSource->AddEventSink(&g_caravanBattleEventSink);
            eventSource->AddEventSink(&g_caravanActivationEventSink);
            logger::info("Player cell attach/detach listener registered for arrival encounters.");
        } else {
            logger::warn("Could not register player cell listener; hostile arrival encounters are unavailable.");
        }
        return true;
    }

    void SetObserverEnabled(bool a_enabled) noexcept
    {
        g_observerEnabled.store(a_enabled, std::memory_order_relaxed);
    }

    std::uint64_t GetObservedCallbackCount() noexcept
    {
        return g_requestId.load(std::memory_order_relaxed) - 1;
    }

    std::uint32_t GetLastCallbackResult() noexcept
    {
        return g_lastCallbackResult.load(std::memory_order_relaxed);
    }

    std::int32_t GetLastFareDialogResult() noexcept
    {
        return g_lastFareDialogResult.load(std::memory_order_relaxed);
    }

    const char* GetLastCostDecision() noexcept
    {
        switch (g_lastCostDecision.load(std::memory_order_relaxed)) {
        case CostDecision::CostsDisabled: return Localized(g_travelCostConfig, "Costs disabled", "Ãœcretler kapalÄ±");
        case CostDecision::InvalidCallback: return Localized(g_travelCostConfig, "Fast Travel callback unavailable", "HÄ±zlÄ± seyahat callback'i bulunamadÄ±");
        case CostDecision::NoDestination: return Localized(g_travelCostConfig, "No destination reference", "Hedef referansÄ± bulunamadÄ±");
        case CostDecision::UnsupportedReference: return Localized(g_travelCostConfig, "Player cell unavailable; vanilla path", "Oyuncunun hÃ¼cresi bulunamadÄ±; normal seyahat kullanÄ±ldÄ±");
        case CostDecision::WorldspaceMismatch: return Localized(g_travelCostConfig, "Destination worldspace not verified", "Hedef dÃ¼nyasÄ± doÄŸrulanamadÄ±");
        case CostDecision::InsufficientGold: return Localized(g_travelCostConfig, "Not enough gold; travel cancelled", "Yeterli altÄ±n yok; seyahat iptal edildi");
        case CostDecision::ConfirmationOpened: return Localized(g_travelCostConfig, "Fare confirmation opened", "Ãœcret onayÄ± aÃ§Ä±ldÄ±");
        case CostDecision::ConfirmationUnavailable: return Localized(g_travelCostConfig, "Fare dialog unavailable; vanilla path", "Ãœcret penceresi aÃ§Ä±lamadÄ±; normal seyahat kullanÄ±ldÄ±");
        case CostDecision::Cancelled: return Localized(g_travelCostConfig, "Fare cancelled; no gold taken", "Seyahat iptal edildi; altÄ±n alÄ±nmadÄ±");
        case CostDecision::PaymentFailed: return Localized(g_travelCostConfig, "Payment failed; travel cancelled", "Ã–deme baÅŸarÄ±sÄ±z; seyahat iptal edildi");
        case CostDecision::FarePaid: return Localized(g_travelCostConfig, "Fare paid", "Ãœcret Ã¶dendi");
        case CostDecision::NotChecked: break;
        }
        return Localized(g_travelCostConfig, "No confirmed travel checked yet", "HenÃ¼z onaylanmÄ±ÅŸ seyahat yok");
    }

    std::int32_t GetLastQuotedFare() noexcept
    {
        return g_lastQuotedFare.load(std::memory_order_relaxed);
    }

    std::int32_t GetLastEstimatedRisk() noexcept
    {
        return g_lastEstimatedRisk.load(std::memory_order_relaxed);
    }

    std::int32_t GetLastRoadEventRoll() noexcept
    {
        return g_lastRoadEventRoll.load(std::memory_order_relaxed);
    }

    bool WasLastRoadEventTriggered() noexcept
    {
        return g_lastRoadEventTriggered.load(std::memory_order_relaxed);
    }

    const char* GetLastRoadEventName() noexcept
    {
        if (!g_lastRoadEventTriggered.load(std::memory_order_relaxed)) {
            return "No event";
        }
        const auto type = g_lastRoadEventType.load(std::memory_order_relaxed);
        if (type < 0 || type >= static_cast<std::int32_t>(RoadEvent::Count)) {
            return "Unknown event";
        }
        return RoadEventName(static_cast<RoadEvent>(type));
    }

    std::int32_t GetLastEncounterSpawnCount() noexcept
    {
        return g_lastEncounterSpawnCount.load(std::memory_order_relaxed);
    }

    std::int32_t GetLastRouteMarkerPoolCount() noexcept
    {
        return g_lastRouteMarkerPoolCount.load(std::memory_order_relaxed);
    }

    std::int32_t GetLastRouteCandidateCount() noexcept
    {
        return g_lastRouteCandidateCount.load(std::memory_order_relaxed);
    }

    std::uint32_t GetRouteWaypointCount() noexcept
    {
        return static_cast<std::uint32_t>(g_routeWaypointRefs.size());
    }

    void ResetPendingTravelEncounter() noexcept
    {
        g_pendingSpawnEncounter.store(0, std::memory_order_relaxed);
        g_pendingArrivalEvent.store(-1, std::memory_order_relaxed);
        g_lockedDestinationFormID.store(0, std::memory_order_relaxed);
        g_lockedRoadEvent.store(-1, std::memory_order_relaxed);
        g_activeCombatQuestFormID.store(0, std::memory_order_relaxed);
        g_pendingArrivalQuestFormID.store(0, std::memory_order_relaxed);
        g_caravanWaitingForRecoveryArrival.store(false, std::memory_order_relaxed);
        g_caravanState.store(CaravanState::Inactive, std::memory_order_relaxed);
        g_caravanDialogOpen.store(false, std::memory_order_relaxed);
        g_caravanTravelCallback = {};
        g_caravanDestination = {};
        g_caravanMidpoint = {};
        g_resumeTravelCallback = {};
        g_resumeDestination = {};
        g_resumeDialogOpen.store(false, std::memory_order_relaxed);
        g_waitingForChestClose.store(false, std::memory_order_relaxed);
        g_pendingSpawnDeadlineMs.store(0, std::memory_order_relaxed);
        g_lastEncounterSpawnCount.store(-1, std::memory_order_relaxed);
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([] { CleanupActiveEncounter(); });
        }
    }

    void SetTravelCostConfig(const Config& a_config) noexcept
    {
        g_travelCostConfig = a_config;
    }
}
