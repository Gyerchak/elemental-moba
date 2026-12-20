River and Sky · Sound library

Place a WAV with the same relative path in your own resource pack to change one sound.
Select your pack in Options → Graphics. Other sounds follow the normal pack order.

ui/          click, back, page, lock, buy, sell, level_up and error
world/       movement, ward and structure sounds, recall, grapple and stealth
             step_<surface>_<take> uses stone, earth, snow, wood or water and takes 0–2
ambience/    stream, leaves, highland and dusk loops that follow the listener
mobs/        attack and death by unit
status/      crowd control cues
en/announce/ and pl/announce/  spoken lines, with English fallback
fx/          existing cast sounds by shape and element
champions/   optional overrides for one kit in a roster pack
hit_<element>, hit_auto, auto_ranged, death, death_champion
ping_0 … ping_5, emote_<name>, companion_0 … companion_8

The music folder sits beside sounds. Menu and match loop. Victory and defeat play once.
Long loops overlap the beginning by one second. Append an exact copy of the first
second of a seamless loop to retain tempo. Store loop masters at 44,100 Hz.
The volume controls for music, ambient sound, voices, interface and effects are independent.
