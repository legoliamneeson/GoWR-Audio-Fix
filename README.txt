GoWRAudioFix v1.8 — Dolby Atmos & Spatial Audio Fix for God of War Ragnarök (PC)
================================================================================

What This Mod Fixes
-------------------
1. Unlocks Dolby Atmos for Home Theater Dynamic Objects:
   GoWR's Wwise audio engine drops MaxDynamicObjectCount to 0 on Dolby Atmos for
   Home Theater (where Windows reports 20 dynamic objects instead of 128). This
   mod patches that threshold check in memory so all 20 real 3D dynamic Atmos
   objects remain active alongside the 7.1.4 static bed.
2. Balanced Loudness Across Both Audio Streams (Zero Clipping):
   Lifts GoWR's quiet 7.1.4 + dynamic-object spatial mix (+9 dB) together with
   its 2D/player-attached WASAPI stream (+7 dB: music, UI, Kratos's close blade
   hits & combat cues), protected by a smooth master bus headroom limiter.
3. Active Subwoofer (LFE) Bass:
   GoWR leaves the spatial LFE channel silent (0.000). This mod smoothly extracts
   sub-80 Hz bass (12 dB/oct LPF) into LFE.
4. Clean Discrete Center, FrontToCenter Steering & Companion Dialogue Leveler:
   Anchors dialogue firmly in the discrete Front Center channel (`CenterToLR=0.0`
   by default so L/R satellites are never overloaded), uses correlated Spatial-Bed
   `FrontToCenter=0.55` steering + close front dynamic object anchoring so front
   companion voices pull out of L/R satellites and into Center even when in-game
   "Center Pan Dialogue" is OFF (without touching 2D WASAPI music or hard-panned
   L/R effects), and applies a smooth upward dialogue leveler
   (`CenterDialogueLevelerDb=6.0`) on FC to lift quiet companion lines without
   boosting silence/ambience or clipping loud Kratos lines.
5. Overhead Presence & Smooth Panning:
   Applies a perceptual elevation lift curve, smooth spherical camera-turn
   panning, and a 1.0 m minimum object radius to prevent close over-the-shoulder
   sounds from whipping behind Kratos.
6. Dolby Atmos for Headphones Mode (Auto-Detected or Manual):
   With `OutputMode=Auto` (default), detects Dolby Atmos for Headphones
   (`maxDyn >= 64` / 8.1.4.4 static bed) and automatically switches to the
   `[Headphones]` profile: natural spherical elevation (no ceiling warp or pinna
   coloration), zero LFE bass duplication, zero phantom-center bleed (discrete FC
   is rendered cleanly by Dolby's HRTF), clean binaural headroom, 0.40 m natural
   close-object radius, and crisp 25 ms spherical turn tracking.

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
