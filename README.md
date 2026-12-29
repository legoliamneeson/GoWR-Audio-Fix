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
3. **Vanilla-Faithful Home Theater Loudness (Zero Clipping):**
   Gently lifts GoWR's 7.1.4 spatial bed (`+3.0 dB`), 3D dynamic objects (`+3.0 dB`), and 2D WASAPI stream (`+2.0 dB`: music, UI, Kratos cues) in lockstep so music, SFX, and satellite objects stay naturally balanced like the original PCM mix, protected by a smooth master bus headroom limiter.
4. **Active Subwoofer (LFE) Bass (Home Theater):**
   GoWR leaves the spatial LFE channel silent (`0.000`). In Home Theater mode, smoothly extracts sub-80 Hz bass (12 dB/oct LPF) into LFE.
5. **Natural 3D Companion Dialogue & Anti-Muffle Listener Fixes (`CameraPanningListener=1`, `KratosObstructionListener=1`):**
   - `CameraPanningListener=1` locks Wwise's `listenerPanningPos` to the Camera so companions in front of the camera on the sled/boat play from the front while companions behind you on foot still play naturally from behind (`DialogueBusMode=Game` by default; optional `DialogueBusMode=Center` if you prefer locking all dialogue to Center).
   - `KratosObstructionListener=1` anchors Wwise's `listenerObstructionPos` to Kratos's head (instead of the behind-the-shoulder camera) so Kratos's body and close camera-angle geometry stop triggering Wwise's Obstruction LPF and muffling nearby companion dialogue, while real walls/doors still obstruct normally.
   - `[CompanionDialogue]` patches the retail English companion banter banks (Atreus, Freya, Brok, Angrboda, Sindri, Ingrid, Thrud, Thor) with subtle near-field gain (`AtreusNearGainDb=2.0`, `FreyaNearGainDb=2.5`, `OtherCompanionsNearGainDb=2.5`, fading to `0 dB` by 12 m) and tight directional near-field spread/blend (`NearField=1`) so close companions stay clear without collapsing 3D directionality.
   - Subtle `DialogueCenterGainDb=1.0` + `CenterDialogueLevelerDb=2.0` keeps close companion dialogue clear without collapsing 3D directionality, while `CenterToLR=0.0` keeps L/R satellites clean.
6. **Overhead Presence, Close-Range Front Focus (`CloseFrontFocus=1`) & Smooth Panning:**
   Gently narrows ultra-close front-hemisphere dynamic objects (`r < 2.2 m`, `|az| < 90°`) toward `FL/FR` on Home Theater so Kratos's close-up weapon swings (like the dodge-back Blades attack) stay on the front stage instead of Wwise's stereo spread throwing them into your side/rear surrounds, while leaving all side/rear and distant world sounds untouched (disabled on `[Headphones]`). Also applies spherical camera-turn smoothing and minimum object radius clamping.

7. **Built-In Real-Time `F10` Audio Overlay (DPI/4K-Scaled, Zero DX12 Conflicts):**
   Press **`F10`** anytime in-game to open a dark-mode control panel with instant live presets (**Faithful (PCM)**, **Balanced**, **Directional**, **Headphones**), all 14 sliders, all 10 toggles, `OutputMode` and `DialogueBusMode` dropdowns, and **Save to `GoWRAudioFix.ini`** / **Reload INI**. Runs on its own Win32 UI thread without hooking DX12 `Present`, so it has zero conflicts with DLSS/FSR Frame Generation, HDR, ReShade, or RenoDX. Disable with `[Overlay] Enabled=0`.

8. **Blades Flame Wave (`Triangle + R1`) Emitter Position Stabilizer:**
   Stabilizes `GoWR.exe`'s Flame Wave (`ev=17441575`) fire-eruption emitters by locking each burst to its true world coordinate (eliminating the engine's 1.2–1.8 m mid-flight attenuation-offset slide and end-of-life snap) and pre-positioning subsequent bursts along the wave's travel vector so they don't spawn at Kratos for 90 ms before jumping outward.

9. **7.1 PCM-Calibrated Atmos Mix, Surround Bed Fix (`PcmSurroundBalance=1`), Impact-Gated LFE, & Universal All-NPC Dialogue Fix:**
   - Fixes `GoWR`'s Wwise 5.1→7.1.4 surround bed inversion (`BL/BR` was `+9 dB` louder than `SL/SR` in Atmos vs. `SL/SR` `+8 dB` louder than `BL/BR` in 7.1 PCM) via power-preserving `PcmSurroundBalance=1`.
   - Calibrates the 7.1.4 bed (`+9.0 dB`), dynamic objects (`0.0 dB`), WASAPI music (`0.0 dB`), center (`+1.5 dB` + `+2.0 dB` leveler), and impact-gated LFE (`0.85`, silent during quiet wind and punchy on hits) directly against 7.1 PCM measurements with zero clipping.
   - Clamps raw world coordinates (`r ≤ 20 m`, `el ≥ -0.25` on Home Theater) passed to `ISpatialAudioObject::SetPosition` to eliminate `179°` below-floor azimuth snaps into rear speakers.
   - Universally patches Wwise's shared NPC dialogue `Attenuation 626536804` across **every** loaded dialogue bank in the entire game (all NPCs, story scenes, side quests, all languages) while keeping `0 m` neutral for Mimir.

10. **v2.15 Full DSP & Engine Audit Upgrades (`ObjectSpreadBlend`, 3rd-Person Elevation Lift, 24 dB/oct Linkwitz-Riley LFE, Linked Limiter):**
    - **`ObjectSpreadBlend=0.25`** (live slider in `F10`): Power-preservingly reconstructs PS5 Tempest / 7.1 PCM speaker spread on zero-spread Microsoft Spatial Sound dynamic objects ($\sqrt{1-b}$ discrete + $\sqrt{b}$ smoothly panned across the nearest 2–3 static 7.1.4 bed channels).
    - **3rd-Person `ElevationLift` & Extended `CloseFrontFocus` (`r < 3.8 m`):** Only lifts true overhead cues above `13°` (`el > 0.22`) with a smooth S-curve so *GoWR*'s downward-pitched camera stops lifting ground-level combat (like Flame Wave) into the ceiling, and monotonically narrows close front-stage swings.
    - **24 dB/oct Linkwitz-Riley 75 Hz Pre-Boost `LfeBassExtract`:** Double-precision 4th-order LPF (`-20 dB` at 120 Hz, eliminating male vocal boom in the sub), gain-compensated across bed/dynamic sliders with stronger dynamic-object impact punch and silent quiet-wind gating.
    - **Linked Multi-Channel Headroom Limiter & Real-Time Audio Thread Hygiene:** Replaces per-channel `tanh` clipping with a linked multi-channel peak limiter + per-sample smoothed slider gains, splits WASAPI/Spatial locks, removes per-line `FlushFileBuffers` disk stalls from audio threads, and frees synchronously unloaded voice bank views.

## Installation

1. Download **`GoWRAudioFix-v2.15.zip`** from the [Releases](../../releases) page.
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
