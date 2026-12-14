# Development Roadmap and Acceptance Criteria

## Phase 1 — Detection foundation

**Implement**
- Plugin initialization and runtime validation.
- Verified world-map Fast Travel detection.
- Destination/origin data capture where safely available.
- Request state machine.
- Logging.
- Save/load and cancellation cleanup.

**Do not implement**
- Gold cost.
- Risk calculations.
- Events.
- Failure outcomes.
- Teleportation or alternate arrival.
- Follower integration.

**Acceptance criteria**
- Builds for Skyrim AE 1.6.1170.
- Logs genuine map Fast Travel requests.
- Does not react to dialogue, quest, carriage, door, or unrelated message boxes.
- Vanilla Fast Travel behaves exactly as before.
- No duplicate request processing.
- No stale state after cancel, load, or cell transition.

## Phase 2 — Cost and confirmation

**Implement**
- Distance calculation with documented units.
- Configurable base and per-distance fee, inspired by [RAB Fast Travel Costs](https://www.nexusmods.com/skyrimspecialedition/mods/23383).
- Pre-travel cost summary and explicit confirmation.
- Insufficient-gold gate: cancel travel before execution when the player cannot cover the quoted amount, following the debt-prevention idea in [Fast Travel Costs Debt Requirements](https://www.nexusmods.com/skyrimspecialedition/mods/46863).
- Optional resource costs (food, drink, and potions) as configurable, separately switchable components; decide exact resource rules before implementation.
- Optional risk/follower surcharges (follower surcharge can remain disabled until integration).
- Exactly-once transaction semantics.

**Acceptance criteria**
- Cancelled requests cost nothing.
- Insufficient gold prevents travel cleanly.
- Confirmed travel charges exactly once.
- No negative gold.
- Failed pre-execution requests are handled consistently.

**Status:** The user confirmed in-game that accepting the fare deducts gold and completes travel. Cancel, insufficient-gold, and exact-once edge cases still need their own checks.

**Modded target support:** If target/worldspace data cannot safely establish a comparable distance, the plugin still opens the fare dialog and charges only the configured base fare.

## Phase 3 — Risk engine and outcome selection

**Implement**
- Base risk and environmental modifiers. (Risk estimate preview implemented; in-game check pending.)
- Time-of-day and weather modifiers. (Night and departure rain/snow modifiers included; in-game check pending.)
- Night-weighted ambush risk, inspired by [Fast Travel Ambushes and Consequences REBORN](https://www.nexusmods.com/skyrimspecialedition/mods/77877).
- Region/terrain modifiers only where data is reliable.
- Configurable maximum risk. (Implemented.)
- Mutually exclusive primary outcome selection.
- Debug calculation logging.

**Acceptance criteria**
- Probabilities are valid and normalized.
- Same request cannot resolve twice.
- Risk values remain within configured bounds.
- Missing environmental data safely omits the modifier.

## Phase 4 — Travel events

**Implement**
- Friendly encounter.
- Weather incident.
- Lost supplies.
- Bandit/creature encounters only after safe placement and cleanup are proven.
- Event cooldowns and duplicate prevention.

**Initial implementation:** Five risk-based events are implemented: bandit toll, friendly guide, storm shelter, lost supplies, and a wolf-blocked pass with ranger escort. Outcomes can grant gold, charge an event fee, consume a healing potion, or cancel travel before the normal fare is charged. Choosing to fight spawns two vanilla bandits or wolves after arrival, only in an exterior cell and at nearby points validated against loaded navmesh triangles; the temporary encounter actors are deleted when the player leaves that cell. Menu Framework includes event enable/disable, hostile encounter toggle, and a test mode that cycles through every event. These are choice-based incidents, not yet a persistent multi-stage story.

**Acceptance criteria**
- Events do not spawn during loading or invalid cell states.
- Actors are cleaned up or persist intentionally without orphan references.
- Event chance is configurable.
- Event resolution cannot softlock travel.

## Phase 5 — Travel failure and safe alternate arrival

**Implement**
- Existing discovered exterior marker selection.
- Worldspace and cell validation.
- Safe fallback to vanilla destination.
- Optional advanced placement only after dedicated tests.

**Acceptance criteria**
- Never place player at unvalidated coordinates.
- No interior, underwater, invalid-worldspace, or inaccessible arrival.
- If no valid alternate exists, vanilla destination is used.
- Save/load remains stable after alternate arrival.

## Phase 6 — Compatibility and release

**Test**
- New game and existing save.
- Save/load before and after travel.
- Cancel and insufficient-gold paths.
- Long-distance and cross-region travel.
- Worldspace boundaries.
- Modded worldspaces where supported.
- Other fast travel and UI mods.
- Runtime performance and log volume.

**Release deliverables**
- DLL and PDB/debug build as appropriate.
- INI template.
- Installation instructions.
- Compatibility notes.
- Known limitations.
- Changelog and test report.
