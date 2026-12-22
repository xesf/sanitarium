Sanitarium for Linux (x86_64), including the Steam Deck

You need your own copy of the game, for example the GOG release. The
program needs X11 (or XWayland), ALSA, and glibc 2.36 or later.

1. Unpack this folder where you want it, for example ~/Games/sanitarium.
2. Create a folder named "data" next to the program, and copy the game's
   files into it: RES.*, SCN.*, SNTRM.DAT, vids.cap, and the Music and
   Vids folders.
3. Start sanitarium.sh.

On the Steam Deck, in Desktop Mode, add sanitarium.sh to Steam with
Games > Add a Non-Steam Game. Then start it from Game Mode.

Saves and settings are in ~/.local/share/Sanitarium.

Help and source code: https://github.com/xesf/sanitarium
