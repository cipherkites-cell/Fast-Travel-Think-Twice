# Technical Plan

## Product definition

**Name:** Fast Travel Think Twice  
**Target:** Skyrim AE 1.6.1170  
**Implementation:** Native SKSE DLL, CommonLibSSE-NG, C++20, CMake  
**Required plugin formats:** None (no required ESP/ESL/ESM)  
**Travel scope:** World-map initiated Fast Travel only  
**Risk model:** Travel events and travel failure both enabled

## User-provided design references

The intended gameplay direction draws inspiration from three existing mods, while this project keeps its own implementation and balance:

- [Fast Travel Ambushes and Consequences REBORN](https://www.nexusmods.com/skyrimspecialedition/mods/77877): configurable ambushes, greater danger at night, and consequences for inadequate supplies.
- [RAB Fast Travel Costs](https://www.nexusmods.com/skyrimspecialedition/mods/23383): trip-distance scaling, configurable gold and supply costs, and possible travel trouble.
- [Fast Travel Costs Debt Requirements](https://www.nexusmods.com/skyrimspecialedition/mods/46863): prevent travel when the player cannot cover the quoted cost.

Implementation order: first establish a reliable distance/cost quote and insufficient-gold cancellation; then add risk and encounters, with night as a documented modifier. Food, drink, and potion consumption remain optional settings and must be presented in the quote before they can be charged. Do not copy scripts, assets, or balance values from these references.

## Design principles

1. Preserve vanilla Fast Travel as the execution mechanism wherever possible.
2. Intercept only confirmed world-map travel requests.
3. Do not replace vanilla teleportation with a custom teleport system in the initial phase.
4. Keep engine operations on the game thread.
5. Treat all engine references as potentially invalid after transitions.
6. Fail open to vanilla behavior if detection or validation is uncertain.
7. Separate detection, cost, risk, outcome selection, event resolution, and arrival validation.
8. Make gameplay values configurable through INI.

## High-level flow

1. Player selects a destination on the world map.
2. Native plugin identifies the genuine Fast Travel request.
3. Plugin validates request scope and destination.
4. Cost and risk are calculated (future phase).
5. Player receives a confirmation summary (future phase).
6. On confirmation, request is committed exactly once.
7. A risk-selected event may ask for a toll/retreat choice before travel is committed.
8. Vanilla travel executes after any fare/event transaction.
9. State is cleared after completion or failure.

## Critical implementation caveat

The exact engine path for map Fast Travel, destination acquisition, confirmation, and completion must be verified against the actual 1.6.1170 runtime and CommonLibSSE-NG headers/source. Do not assume a message-box callback alone provides all required information. Do not guess offsets or signatures. If a reliable pre-execution interception point cannot be established, document the limitation and investigate a verified alternative before implementing gameplay changes.

## Suggested modules

- `FastTravelHook`: verified hook/dispatch layer.
- `TravelValidator`: scope and validity checks.
- `TravelState`: state machine and request identity.
- `CostManager`: future gold calculation and transaction.
- `RiskManager`: risk calculation and event selection input.
- `EventManager`: future persistent story chains; the initial weighted choice pool is integrated in the travel hook without actor spawning.
- `EventManager`: future event selection and resolution.
- `ArrivalManager`: future safe alternate arrival.
- `TimeManager`: travel time/context calculations.
- `FollowerManager`: future follower integration.
- `ConfigManager`: INI parsing and validation.
- `Logger`: structured, configurable logging.

## Risk calculation concept

Initial conceptual model:

`risk = clamp(baseRisk + nightModifier + weatherModifier + regionModifier + terrainModifier + distanceModifier, 0, maximumRisk)`

These are design inputs, not finalized gameplay values. Avoid double-counting and document how each modifier is derived.

## Outcome model

Choose exactly one primary outcome per travel request:
- Normal arrival.
- Travel event.
- Travel failure.

An event may produce secondary effects. A failed travel may use a safe alternate discovered marker, or fall back to the vanilla destination if no safe alternate exists.

## Arrival safety

Never use an arbitrary random coordinate as an arrival point. The first implementation should prefer known, valid exterior markers. Validate references and worldspace compatibility. If validation fails, use a safe fallback. Dynamic navmesh-based placement is a later, higher-risk feature.

## Save/load and lifecycle

- Clear incomplete transient state on load/new game.
- Do not serialize raw pointers.
- Reacquire references from stable identifiers when possible.
- Guard against duplicate requests.
- Ensure cancellation and failure paths return to Idle.
- Do not run event spawning during loading screens or unstable cell transitions.

## Compatibility

- Preserve vanilla restrictions by default.
- Do not affect carriage or scripted travel.
- Detect conflicts with other mods hooking the same travel path.
- Log hook initialization failures and avoid partial unsafe operation.
