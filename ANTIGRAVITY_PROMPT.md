# ANTIGRAVITY MASTER PROMPT
## Fast Travel Think Twice — Skyrim AE 1.6.1170

You are developing a native SKSE plugin named **Fast Travel Think Twice** for Skyrim Anniversary Edition runtime **1.6.1170**.

Read `docs/TECHNICAL_PLAN.md` and `docs/ROADMAP.md` before making changes. Use `config/FastTravelThinkTwice.ini` as the initial configuration reference.

## 1. Non-negotiable project constraints

- Runtime target: Skyrim AE 1.6.1170.
- SKSE64 plugin using CommonLibSSE-NG.
- C++20 and CMake.
- Native DLL architecture.
- No required ESP, ESL, ESM, Papyrus, or external gameplay framework.
- INI configuration.
- Only intercept Fast Travel initiated from the **world map**.
- Do not alter carriage travel, scripted travel, door transitions, quest teleportation, or unrelated message boxes.
- Preserve vanilla travel restrictions and behavior unless a later requirement explicitly changes them.
- Do not invent engine functions, CommonLib APIs, offsets, relocation IDs, or hook signatures.

## 2. Development workflow

Work in small, verifiable phases.

**Start with Phase 1 only.** Do not implement cost, risk, events, random arrival, follower integration, or survival mechanics until Phase 1 has been built and tested.

Before implementing a hook:
1. Inspect the repository and installed CommonLibSSE-NG headers.
2. Confirm the exact runtime version and relevant engine types.
3. Identify the actual world-map Fast Travel confirmation path.
4. Verify the hook target, function signature, calling convention, and relocation/address source.
5. Document why the hook is specific to world-map Fast Travel.
6. If the target cannot be verified, stop and report the missing evidence rather than guessing.

## 3. Phase 1 — World-map Fast Travel detection

Implement a reliable detection layer that can identify a genuine world-map Fast Travel request and collect, where safely available:

- Player's current position.
- Player's current worldspace/cell context.
- Selected destination reference or marker.
- Destination position and worldspace.
- Confirmation / cancellation outcome.
- Travel execution and completion lifecycle, if observable through verified engine events or hooks.

The plugin must not perform custom teleportation in this phase.

### Required state machine

Implement an explicit state machine:

- `Idle`
- `Requested`
- `Validating`
- `AwaitingConfirmation`
- `Committed`
- `Executing`
- `Completed`
- `Cancelled`
- `Failed`

Requirements:
- Validate every transition.
- Prevent duplicate processing of one request.
- Give each request a unique internal request identifier.
- Clear stale state on cancellation, failure, load, and new game.
- Do not retain unsafe engine references across cell transitions or save/load.
- Store stable identifiers or reacquire references when needed.

### Phase 1 logging

Create a dedicated log at:

`Documents/My Games/Skyrim Special Edition/SKSE/FastTravelThinkTwice.log`

Log at least:
- Plugin initialization and detected runtime.
- Hook initialization success/failure.
- Genuine world-map travel request detection.
- Destination details, if valid.
- Player origin details.
- Confirmation and cancellation.
- Execution/completion observations.
- Invalid references and recoverable errors.

Logging must be configurable and must not flood the log every frame.

### Phase 1 safety

- Do not poll every frame.
- Do not access engine objects from arbitrary worker threads.
- Perform engine object operations on the appropriate game thread.
- Do not block the UI or game thread with expensive work.
- Do not intercept unrelated message boxes.
- Do not charge gold or change gameplay in Phase 1.
- Do not move the player or followers.
- Fail safely: if detection is uncertain, leave vanilla behavior untouched.
- Avoid unsafe pointer retention and stale handles.
- Ensure clean behavior through save/load and cell transitions.

## 4. Phase 1 deliverables

Produce:
1. Complete C++ source code.
2. CMake configuration.
3. SKSE plugin metadata/version information.
4. INI template.
5. Build instructions for the target runtime.
6. Hook and lifecycle documentation.
7. A test checklist with expected log output.
8. A clear list of any unresolved engine details.

Do not claim compatibility until the plugin has been built and tested against Skyrim AE 1.6.1170.

## 5. Future architecture — design now, implement later

Keep the code modular so these systems can be added without rewriting the detection layer:

- `TravelValidator`
- `CostManager`
- `RiskManager`
- `EventManager`
- `ArrivalManager`
- `TimeManager`
- `FollowerManager`
- `ConfigManager`
- `Logger`
- `TravelState`

Suggested source layout:

```text
src/
  Main.cpp
  Plugin.cpp
  Hooks/
    FastTravelHook.cpp
    MapTravelHook.cpp
  Systems/
    TravelValidator.cpp
    CostManager.cpp
    RiskManager.cpp
    EventManager.cpp
    ArrivalManager.cpp
    TimeManager.cpp
    FollowerManager.cpp
  Core/
    Config.cpp
    Logger.cpp
    Random.cpp
    TravelState.cpp
  Utilities/
    Distance.cpp
    Worldspace.cpp
    SafePlacement.cpp
include/
config/
CMakeLists.txt
```

Do not create empty speculative engine wrappers just to match this layout. Add modules when they have a real implementation or a well-defined interface.

## 6. Future gameplay design requirements

### Cost Engine
- Calculate cost from travel distance, base fee, risk surcharge, and optional follower surcharge.
- Check available gold before committing.
- Display the total before confirmation.
- Deduct exactly once, only after player confirmation and immediately before travel execution.
- Cancellation or rejected requests must not charge the player.
- Never allow negative gold.
- If execution fails before it starts, handle refund safely and consistently.

Initial tunable values are in `config/FastTravelThinkTwice.ini`. Treat them as balancing defaults, not final design truth.

### Risk Engine
Combine base risk with configurable modifiers such as:
- Night travel.
- Bad weather.
- Dangerous region.
- Mountainous terrain.
- Long distance.
- Lack of travel preparation (future feature).

Clamp the final risk to a configurable maximum. Avoid double-counting overlapping conditions. Make calculations deterministic for a given request seed where practical, and log the calculation in debug mode.

### Mutually exclusive travel outcomes
A travel request should resolve to one primary outcome:
- Normal arrival.
- Travel event.
- Travel failure.

An event may have secondary consequences, but contradictory primary outcomes must not occur. Probabilities must be normalized and configurable.

### Travel Events
Future event categories:
- Bandit ambush.
- Creature encounter.
- Weather incident.
- Lost supplies.
- Friendly traveler encounter.

Do not spawn actors or create encounters until safe placement, cell state, and cleanup behavior are implemented and tested.

### Travel Failure and Arrival
- Prefer selecting a valid existing discovered exterior marker for alternate arrival in the first implementation.
- Never choose arbitrary unvalidated coordinates.
- Validate worldspace, cell, water, navmesh/ground placement, and reachable safe location as applicable.
- If no safe alternate arrival exists, fall back to vanilla destination rather than risking a broken save or player placement.
- Never leave the player inside geometry, underwater, outside valid world bounds, or in an unloaded/invalid cell.

### Scope
- Only world-map Fast Travel.
- Do not silently affect carriage, scripted, quest, or door travel.
- Preserve vanilla restrictions by default.

## 7. Future integration

Follower Unbound integration is planned for a later release, not Phase 1.

Do not assume followers can safely be teleported or updated during a loading transition. Design a future interface that can query follower participation and apply post-travel state changes only after the player has safely arrived and relevant references are valid.

## 8. Required response after each phase

At the end of each phase, report:
- Files created/modified.
- Exact engine hook or event used and evidence supporting it.
- Build result.
- Runtime tested (or explicitly state not tested).
- Known limitations.
- Test steps and expected results.
- Any unresolved risks.

**First action:** inspect the workspace and dependencies, then produce a short implementation report for Phase 1. After that, implement Phase 1 only.
