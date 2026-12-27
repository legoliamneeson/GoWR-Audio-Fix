GoWRAudioFix v2.12 — Dolby Atmos & Spatial Audio Fix for God of War Ragnarök (PC)
=================================================================================

What This Mod Fixes
-------------------
1. Unlocks Dolby Atmos for Home Theater Dynamic Objects:
   GoWR's Wwise audio engine drops MaxDynamicObjectCount to 0 on Dolby Atmos for
   Home Theater (where Windows reports 20 dynamic objects instead of 128). This
   mod patches that threshold check in memory so all 20 real 3D dynamic Atmos
   objects remain active alongside the 7.1.4 static bed.
2. Vanilla-Faithful Loudness Balance Across Both Audio Streams (Zero Clipping):
   Gently lifts GoWR's 7.1.4 spatial bed (+3.0 dB), 3D dynamic objects (+3.0 dB),
   and 2D WASAPI stream (+2.0 dB: music, UI, Kratos cues) in lockstep so music,
   SFX, and pinpoint satellite objects stay naturally blended like the original
   game mix, protected by a smooth master bus headroom limiter.
3. Active Subwoofer (LFE) Bass:
   GoWR leaves the spatial LFE channel silent (0.000). This mod smoothly extracts
   sub-80 Hz bass (12 dB/oct LPF) into LFE.
4. Natural 3D Companion Dialogue & Anti-Muffle Listener Fix:
   - `CameraPanningListener=1` locks Wwise's `listenerPanningPos` to the Camera
     so companions in front of the camera on the sled/boat play from the front
     while companions behind you on foot still play naturally from behind.
   - `KratosObstructionListener=1` anchors Wwise's `listenerObstructionPos` to
     Kratos's head (instead of the behind-the-shoulder camera) so Kratos's body
     and close camera-angle geometry stop triggering Wwise's Obstruction LPF and
     muffling nearby companion dialogue, while real walls/doors still obstruct.
   - `[CompanionDialogue]` patches the retail English companion banter banks
     (Atreus, Freya, Brok, Angrboda, Sindri, Ingrid, Thrud, Thor) with subtle
     near-field gain (`AtreusNearGainDb=2.0`, `FreyaNearGainDb=2.5`,
     `OtherCompanionsNearGainDb=2.5`, fading to 0 dB by 12m) and tight
     directional near-field spread/blend (`NearField=1`) so close companions
     stay clear without losing 3D directionality.
   - Subtle `DialogueCenterGainDb=1.0` + `CenterDialogueLevelerDb=2.0` keeps
     close companion dialogue clear without overpowering 3D directionality or
     L/R satellites (`CenterToLR=0.0`). Set `DialogueBusMode=Center` if you
     prefer locking all dialogue strictly to Center.
5. Overhead Presence, Close-Range Front Focus & Smooth Panning:
   Applies a perceptual elevation lift curve, `CloseFrontFocus=1` (gently
   narrows ultra-close front-hemisphere weapon swings like dodge-back Blades
   from +/-65..76 deg back onto FL/FR so they stay on the front stage instead of
   jumping into side/rear surrounds, while leaving side/rear and distant objects
   untouched), smooth spherical camera-turn panning, and a 1.0 m minimum radius.
6. Dolby Atmos for Headphones Mode (Auto-Detected or Manual):
   With `OutputMode=Auto` (default), detects Dolby Atmos for Headphones
   (`maxDyn >= 64` / 8.1.4.4 static bed) and automatically switches to the
   `[Headphones]` profile: natural spherical elevation (no ceiling warp or pinna
   coloration), zero LFE bass duplication, zero phantom-center bleed (discrete FC
   is rendered cleanly by Dolby's HRTF), clean binaural headroom, 0.40 m natural
   close-object radius, and crisp 25 ms spherical turn tracking.

7. Built-In Real-Time F10 Audio Overlay (Zero Graphics Conflicts):
   Press `F10` anytime in-game to open a dark-mode, DPI/4K-scaled control panel
   with instant live presets (`Faithful (PCM)`, `Balanced`, `Directional`,
   `Headphones`), all 14 sliders, all 10 toggles, `OutputMode` & `DialogueBusMode`
   dropdowns, and `Save to GoWRAudioFix.ini` / `Reload INI`. Runs in a separate
   Win32 window without hooking DX12 `Present`, so it has zero conflicts with
   DLSS/FSR Frame Generation, HDR, ReShade, or RenoDX. Disable with `[Overlay] Enabled=0`.

Installation
------------
1. Extract `version.dll` and `GoWRAudioFix.ini` directly into your God of War
   Ragnarök folder (next to `GoWR.exe`), e.g.:
     ...\steamapps\common\God of War Ragnarok\
2. Make sure "Dolby Atmos for Home Theater" (or your preferred Windows Spatial
   Sound format) is enabled in Windows Sound settings.
3. Launch the game. Compatible with ReShade / RenoDX (`dxgi.dll`).

Uninstallation
--------------
Delete `version.dll`, `GoWRAudioFix.ini`, and (if enabled) `GoWRAudioLog.log`
from your God of War Ragnarök folder.

Tuning (GoWRAudioFix.ini)
-------------------------
- SpatialBedGainDb / DynamicObjectGainDb / WasapiStereoGainDb:
    Adjust overall loudness or balance between world/enemies (Spatial) and
    music/UI/Kratos hits (WASAPI).
- DialogueCenterGainDb:
    Trim or boost center-channel dialogue relative to the bed.
- CenterToLR:
    Set to 0.0 if you have a dedicated physical center speaker and prefer
    discrete FC only; 0.35-0.50 for TV speakers / soundbars / phantom center.
- LogFile:
    Set to 1 to generate `GoWRAudioLog.log` for diagnostics.
