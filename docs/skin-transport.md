# Match and replay skins

Protocol 47 skin messages still carry a byte count and optional BMP. An optional `SKN1` trailer carries the exact internal kit name and a skin key. The kit name is limited to 96 bytes without control characters. Skin keys are limited to 64 ASCII letters, digits, hyphens and underscores. A skin with a local GLB and no portrait can send a zero-length BMP with this trailer. Older peers keep their existing portrait behavior.

The server accepts a skin from its owning lobby connection for that connection's current pick. Match start checks that the spawned kit owns the uploaded appearance. A different pick clears the appearance. Match packets identify the spawned unit, and receivers require the current match roster's exact kit name and a locally installed skin. Without a local match, they render the kit's base. Full models remain local. The existing remote skin and viewer override settings still apply. Legacy portraits can identify a model when their bytes match exactly one installed skin.

New recordings can store the skin key beside the recorded kit and player. They contain no skin images or file paths. The original replay track and footer remain readable by protocol 47 readers, while recordings without skin keys play with the base appearance. Replays use the viewer's installed pack and skin display settings.

Check a model-only skin with two clients, a mixed protocol-47 pair, a forced kit swap, a reconnect and a spectator with remote skins disabled. Check older replays and a recording with a model-only skin in both full playback and the portable track viewer.
