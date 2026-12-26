Own champions: put .champ files here (one champion per file). How to write one: docs/champion-file.md.
The champion maker saves into custom_makers/champions/. The game reads both folders.
The twelve included champions are optional in practice. See docs/own-champions.md for their roles and skills.
Leave the lobby or stop the running server before changing your selection.
Open Collection -> Own champions. Choose Enable and test, or Test in practice if already enabled.
Enable adds a champion to practice and Host a match. Disable removes it from your selection.
Host a server and the standalone server read all eligible public files when own champions are allowed.

For private practice, put the filename (including .champ) on a line in dev_share_private.txt
in the game folder. Private champions are also available when watching their replays on this PC.
The game excludes private files from shared lobbies, dedicated servers and developer sync.
When joining another server, choose from that server's roster.

custom_champions/_server/ holds the copies of the champions a server sent while you were on it. The game does not
read that folder (they play only while you are on that server).

[U-769] The game has no built-in champions any more: the champions come from champion packs
(resourcepacks/<pack>/champions_data/, e.g. Avatar Legends) and from these files. A file may start from another
champion with "base = <name>" (a pack champion or an own one); without it, it starts from neutral values.
