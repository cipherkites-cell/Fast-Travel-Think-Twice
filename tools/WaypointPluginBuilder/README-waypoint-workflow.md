# Curated waypoint workflow

`PrepareXEditWaypoints.py` reads the navmesh survey and selects 24 Tamriel stops. The survey candidates were accepted only when their navmesh triangle was within the exterior cell, not steep, and at least 64 world units above the cell water surface. It writes a CSV for review and an xEdit Pascal script that adds invisible XMarker references to the existing cells.

The script uses xEdit's `Add()` API so it adds references under the original CELL/WRLD groups instead of serializing shallow copies of the worldspace and cell records. Run it from the active MO2 profile with Skyrim.esm and the plugins that alter the selected cells loaded. xEdit prompts for the new plugin name; save it as `FastTravelThinkTwiceWaypoints.esp`.

The selected coordinates are dry, walkable navmesh points. Road, bridge, and forest semantics still need visual confirmation in game before enabling the plugin; the current computer-use permission denied access to the xEdit window, so the ESP has not been generated or installed.

The older broad waypoint ESP remains disabled. Do not enable it.
