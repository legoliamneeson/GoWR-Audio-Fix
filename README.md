# GoWRAudioFix — Dolby Atmos & Spatial Audio Fix for God of War Ragnarök (PC)

Runtime `version.dll` proxy for **God of War Ragnarök (PC)** that fixes Dolby Atmos for Home Theater dynamic object dropouts, balances spatial & 2D loudness, restores LFE bass, and adds an auto-detected **Dolby Atmos for Headphones** mode. No game files are modified.

## Features

1. **Unlocks Dolby Atmos for Home Theater Dynamic Objects (`FixHomeTheaterDynamicObjects=1`):**
   GoWR's Wwise audio engine drops `MaxDynamicObjectCount` to `0` on Dolby Atmos for Home Theater (where Windows reports 20 dynamic objects instead of 128). This mod patches that threshold check in memory so all 20 real 3D dynamic Atmos objects remain active alongside the 7.1.4 static bed.
2. **Dolby Atmos for Headphones Mode (`OutputMode=Auto | HomeTheater | Headphones`):**
   With `OutputMode=Auto` (default), detects **Dolby Atmos for Headphones** (`maxDyn >= 64` / 8.1.4.4 static bed) and automatically switches to the `[Headphones]` profile:
   - Natural spherical elevation (disables ceiling-bounce warp and `+25%` pinna coloration)
   - Zero LFE bass duplication (`LfeBassExtract=0.0`, preventing double-bass phase cancellation on headphones)
   - Zero phantom-center bleed (`CenterToLR=0.0`, since Dolby Atmos for Headphones renders discrete Front Center natively)
   - Clean binaural headroom (`+2 dB` spatial / `0 dB` WASAPI stereo)
   - Closer natural close-object radius (`0.40 m`) and crisp `25 ms` spherical turn tracking
3. **Balanced Home Theater Loudness (Zero Clipping):**
   Lifts GoWR's quiet 7.1.4 + dynamic-object spatial mix (`+9 dB`) together with its 2D/player-attached WASAPI stream (`+7 dB`: music, UI, Kratos's close combat cues), protected by a smooth master bus headroom limiter.
4. **Active Subwoofer (LFE) Bass (Home Theater):**
   GoWR leaves the spatial LFE channel silent (`0.000`). In Home Theater mode, smoothly extracts sub-80 Hz bass (12 dB/oct LPF) into LFE.
5. **Wwise `"VO"` Dialogue Bus Fix (`DialogueBusMode=Front3`) & Companion Leveler:**
   When in-game `Center Pan Dialogue` is OFF, GoWR leaves Wwise's `"VO"` bus at `Same as Parent`, promoting companion dialogue (Atreus, Mimir on Kratos's hip, Freya) into zero-spread Dynamic Atmos Objects or quiet rear channels. `DialogueBusMode=Front3` (default) configures **only** the `"VO"` bus to **3.0 (`FL | FC | FR`)** via `AK::SoundEngine::SetBusConfig` — keeping companions naturally panned across the front stage and completely audible even when behind Kratos, while leaving enemies, SFX, music, and overhead Atmos heights 100% 3D. Paired with `CenterToLR=0.0`, gentle `FrontToCenter=0.25`, and the `CenterDialogueLevelerDb=6.0` upward leveler on `FC`.
6. **Overhead Presence & Smooth Panning:**
   Applies spherical camera-turn smoothing (auto-resetting on recycled object slots) and minimum object radius clamping to prevent ultra-close sounds from whipping behind Kratos.

## Installation

1. Download **`GoWRAudioFix-v1.9.zip`** from the [Releases](../../releases) page.
2. Extract `version.dll` and `GoWRAudioFix.ini` into your God of War Ragnarök folder (next to `GoWR.exe`), e.g.:
   `...\steamapps\common\God of War Ragnarok\`
3. Enable **Dolby Atmos for Home Theater** or **Dolby Atmos for Headphones** in Windows Sound settings.
4. Launch the game. Compatible with ReShade / RenoDX (`dxgi.dll`).

## Uninstallation

Delete `version.dll`, `GoWRAudioFix.ini`, and (if enabled) `GoWRAudioLog.log` from your God of War Ragnarök folder.

## Configuration (`GoWRAudioFix.ini`)

- `OutputMode=Auto` — `Auto` (detects Home Theater vs. Headphones), `HomeTheater`, or `Headphones`.
- `[Audio]` — Home Theater / soundbar / AVR tuning (`SpatialBedGainDb`, `DialogueCenterGainDb`, `DynamicObjectGainDb`, `HeightBedGainDb`, `WasapiStereoGainDb`, `LfeBassExtract`, `CenterToLR`, `MinObjectRadius`).
- `[Headphones]` — Dolby Atmos for Headphones tuning (auto-selected on DAfH or when `OutputMode=Headphones`).
- `[Debug] LogFile=1` — Writes `GoWRAudioLog.log` next to `GoWR.exe` with active mode and telemetry diagnostics.

## Building

From a Visual Studio 2022 BuildTools x64 environment with `clang-cl` and the Windows SDK installed:

```cmd
build.cmd
```

Outputs `build\version.dll`.
