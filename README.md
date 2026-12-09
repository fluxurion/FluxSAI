# FluxSAI (C++20 / RmlUi 6)

A native C++20 desktop application for editing **HeronCore** and **TrinityCore / BfaCore** SmartAI / SmartScripts, built with **RmlUi 6 + SDL2 + OpenGL 3.3 Core + FreeType + MySQL 8.0 C API (`libmysql`)**.

## Screenshots

| | |
|---|---|
| ![Welcome Screen](Screenshots/1.png) | ![Script Editor — Classic Mode](Screenshots/2.png) |
| ![Script Editor — Compact Mode](Screenshots/3.png) | ![Conditions Editor](Screenshots/4.png) |

## Features

- **Native C++20 + RmlUi 6 Glassmorphic UI** — Animated OpenGL3 radial-blob & hex-particle backdrop with Dark and Light themes, matching the original FluxSAI aesthetic without WebView/Node/Rust overhead
- **Core Compatibility Switch (`HeronCore` / `TrinityCore`)** — Toggleable in **Options** or via the sidebar footer badge (defaults to **HeronCore**):
  - **HeronCore Mode**:
    - 14 Source Types (`0..13`, including `AreaTriggerEntity`, `AreaTriggerEntityCustom`, `EventObject`)
    - 93 Smart Events (`0..92`, including `SUMMONED_UNIT_DIES`, `ON_SPELL_CAST/FAILED/START`, `CHECK_DIST_TO_HOME`, `EVENTOBJECT_ONTRIGGER/OFFTRIGGER`, `ON_TAXIPATHTO`, `ON_APPLY_OR_REMOVE_AURA`)
    - HeronCore Actions (`0..128`, Core Actions `200..233`, PhasingHandler `235: SET_INGAME_PHASE_ID`, `236: SET_INGAME_PHASE_GROUP`)
    - HeronCore Targets (`0..26`, `125..129`) & `target_param4`
    - HeronCore `Difficulties` column on `smart_scripts`
    - 77 Condition Types (`0..76`) and 36 Condition Source Types (`0..35`), 13-column `conditions` table
    - `creature_template_wdb` (`Name1`) name lookup & `creature_template` `AIName` check
  - **TrinityCore / BfaCore Mode**:
    - 30-column `smart_scripts` (`event_param_string`), 14-column `conditions` (`ErrorType`), Ashamane `201..215` & BfaCore `1005` actions
- **Classic & Compact View Styles** — Switch between streamlined inline pill editing and detailed Classic grids
- **Searchable Dropdowns & Flag Bitmask Popup** — Filter events, actions, targets, and conditions by ID, name, or tooltip
- **Direct MySQL 8.0 Integration** — Asynchronous non-blocking queries for Entry/GUID, Name, Action, and Event search, Save to DB, Delete, and Timed Actionlist inspection
- **Column-Aware SQL Import & Syntax-Highlighted SQL Preview** — Parses both HeronCore (31-col) and TrinityCore (30-col) `smart_scripts` / `conditions` dumps
- **Reviewed database saves** — Review SmartScript and condition additions, updates, and removals before confirming. Validation errors block saving; warnings do not. Online loads provide a baseline for conflict detection, and confirmation checks the reviewed snapshot again inside an InnoDB transaction.
- **Script-chain navigation** — Follow `LINK` targets and jump back to the calling row, or inspect a Timed Actionlist and close it to return to its caller.
- **Bilingual UI (EN / HU)** & Auto-Save / Offline Cache in `%APPDATA%\FluxSAI`

## Prerequisites

- Visual Studio 2022 (MSVC C++20, x64)
- CMake 3.24+
- MySQL Server 8.0 (`C:/Program Files/MySQL/MySQL Server 8.0`, or pass `-DMYSQL_ROOT=...`)
- Internet access on first CMake configure to fetch SDL2, FreeType, nlohmann/json, and RmlUi 6.0

## Build

```bat
cmake -B build -S . -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

Or run `build.bat`. The executable and `ui/` assets will be generated in `build/Release/FluxSAI.exe`.

## Verification Tests

```bat
build\Release\FluxSAI.exe --self-test
build\Release\FluxSAI.exe --smoke-test
```

## License

GPL-2.0 (compatible with TrinityCore / HeronCore).
