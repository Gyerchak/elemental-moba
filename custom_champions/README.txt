Own champions: put .champ files here (one champion per file). How to write one: docs/champion-file.md.
The champion maker saves into custom_makers/champions/ (the game reads both folders). Switch them on in
Menu -> Own champions.

custom_champions/_server/ holds the copies of the champions a server sent while you were on it. The game does not
read that folder (they play only while you are on that server).

[U-769] The game has no built-in champions any more: the champions come from champion packs
(resourcepacks/<pack>/champions_data/, e.g. Avatar Legends) and from these files. A file may start from another
champion with "base = <name>" (a pack champion or an own one); without it, it starts from neutral values.
