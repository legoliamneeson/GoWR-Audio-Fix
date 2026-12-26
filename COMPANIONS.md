# GoWR v2.9 companion diagnostics

The English standard banter banks for Freya and Atreus retain the v2.8.1 settings. OtherCompanionsNearGainDb controls Brok, Angrboda, Sindri, Ingrid, Thrud and Thor together (0 to 6 dB). The default 4.5 dB boost fades to zero at 12 meters. NearField enables directional smoothing, pitch compensation, positioning blend and spread.

Thor uses the full processing for action and combat. His level bank shares sounds with eavesdrop scenes, so only verified unique level events receive emitter correction. Special scene banks are unchanged. Matching is by bank and event, not by quest or allegiance.

Check GoWRAudioLog.log for VOICE_BANK_PATCH or VOICE_BANK_SKIP and the dialogue TSV for character line markers and NEAR_OUTPUT. Logs start automatically in this diagnostic package.
