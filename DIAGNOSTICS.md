# GoWR v2.7 diagnostic build

Build with build.cmd or run test-diagnostics.cmd from the project directory.
Enable both LogFile=1 and DialogueDiagnostics=1 under [Debug] before launching.
Play normally. No key press is needed. Try to include a conversation with a
camera turn, and another where the speaker turns while the camera stays still.
Keep the first session short. Quit and retain GoWRAudioLog.log before relaunch.
The timestamped GoWR-Dialogue-*.tsv persists per run, capped at 256 MiB.
No PCM or microphone recordings. Set both debug flags to 0 and restart to disable.

## Interpreting the TSV

Milliseconds since proxy initialization. Names and roles of Wwise functions
are inferred from the inspected image. Check the main log for skipped hooks.
REG includes a registration name when supplied. EVENT key is the candidate
event ID, aux the returned playing ID. RTPC key is a parameter ID, a its value,
aux the playing ID. POS and POS_FIRST have xyz in a/b/c, POS_EXTRA covers up to three more transforms. OBS and MULTI give candidate obstruction
and occlusion inputs in a/b, with listener key. MULTI has total count c and index
aux (first eight only). Numeric IDs may be reused. Correlate by time and REG.
Position, RTPC and obstruction samples are throttled. DROPPED key is the count
lost to queue contention or overflow since the previous report.

PRE and POST are spatial buffers before and after proxy processing, before
Windows rendering. Object is a reusable slot, NOT a Wwise ID. Key 0-12 maps to
FL FR FC LFE SL SR BL BR TFL TFR TBL TBR dynamic. XYZ records dynamic input
coordinates. WASAPI is a separate pre-trim client slot with channel key 0 or 1.
For these meters a/b are broadband and approximate 2-5 kHz RMS dBFS, c is sample
count. Assumes 48 kHz spatial audio. Silent windows omitted. These are mixed
signals. No definitive VO isolation, event-to-Atmos mapping or LPF cutoff.

## Automatic orientation trace

Object 0 is the primary listener on the tested build. POS rows record forward
vectors fx/fy/fz and positions a/b/c. Index starts at zero. The first four
transforms per multi-position call are sampled. For emitters, facing_deg is
the angle from emitter forward toward the listener (0 facing it, 180 away).
listener_deg measures listener forward toward the emitter (0 in front, 180
behind). Distance uses engine units. The listener must be at most 200 ms old.
Unavailable angles are -1. Change bit 1 marks a facing transition, bit 2 a
listener-relative transition, with 75/105 degree hysteresis. Both can occur.
These are acoustic transforms, not verified head poses or audible filter values.
The trace includes non-dialogue sources. No automatic speech classification.

## v2.7 Freya proximity comparison

Requires both diagnostics switches. [CompanionDialogue] FreyaNearGainDb=4.5
sets the gain through 2 Wwise distance units. Linear interpolation reaches
+4 at 3, +3 at 5, +1.5 at 8 and zero at and beyond 12. Editing the near gain
scales the whole curve proportionally (0 to 6 dB). Restart after edits.
Set 0 for stock Freya behavior with the existing output mix.

The six verified English Freya banter banks use temporary memory copies.
The isolated mixer retains the game's spatialization, EQ, Seismix and
attenuation. An additive voice Volume curve uses built-in distance 2790875959.
The main log reports GAIN_BANK_PATCH and loadResult=1 when submission succeeds.
GAIN_BANK_SKIP indicates validation or cache limits prevented the change.
FREYA_LINE marks matching events. These are not isolated voice measurements.
Check limiter and clipping counters after a test. No keys are required.
## v2.8 Freya and Atreus near-field comparison

Automatic logging requires LogFile=1 and DialogueDiagnostics=1. Restart after
INI changes. The two NearGainDb settings independently control the intended
near boost (0 to 6 dB). NearField=0 disables spread, blend, smoothing and pitch
independently of gain. PitchCompensation=0 disables just pitch adjustment.

The six verified English banter banks per character receive private copies.
Freya retains the v2.7 gain curve. Atreus uses the dry attenuation curve,
preserving the Is_Atreus_Player attenuation switch and auxiliary send curve.
His dry curve approximates the authored rolloff from 12 to 50 units.
The speaker/3D mix runs from 60 to 100 over 10 units. Spread falls from
45 to zero over three. EQ and Seismix remain game-controlled.

ATTEN_ORIGIN records the game listener manager's attenuation point in Wwise
coordinates, not an internal Wwise DSP readback. NEAR_INPUT a/b/c give camera
distance, distance from the attenuation point (-1 unavailable) and pitch
in degrees. Aux is the number of transforms. NEAR_OUTPUT is a corrected
single transform. Multiple positions pass through intact. FREYA_LINE and
ATREUS_LINE are event matches. VOICE_BANK_PATCH with loadResult=1 means
a bank submission succeeded. Check for VOICE_BANK_SKIP.

Runtime geometry follows the verified dialogue emitter until another event,
registration, or eight seconds. This cannot isolate a simultaneous sound
already playing on that emitter. Atreus geometry stops on the player RTPC.
Shared Atreus banter banks retain the authored player switch but cannot
guarantee no player-mode blend changes. Verify both roles in gameplay.
