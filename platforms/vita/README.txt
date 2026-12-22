Sanitarium for PlayStation Vita and PS TV

This package has not been tried on a real Vita yet. Please report what
you see.

You need a Vita or a PS TV that runs homebrew (HENkaku or Enso), and your
own copy of the game, for example the GOG release.

1. Install sanitarium-vita-VERSION.vpk with VitaShell.
2. Copy the game's files to ux0:data/sanitarium/ on the memory card:
   RES.*, SCN.*, SNTRM.DAT, vids.cap, and the Music and Vids folders. They
   take about 2.1 GB. You can also copy the whole install folder there.
3. Start Sanitarium from the LiveArea.

Controls:
   left stick, d-pad    walk
   X                    use, talk, choose
   O                    back, skip a line
   Square, held         show every hotspot
   Triangle             inventory
   L, R                 previous and next hotspot
   R, held to walk      run
   L and R together     Max says something
   Start                menu
   Select               switch the view: wide or 4:3
   touch screen         tap to use something or to walk there, tap twice
                        to run, two fingers to walk towards the first one

If your Vita uses O to confirm, X and O change places. On a PS TV, a
DualShock's R2 runs, L2 shows the hotspots and R3 is for the remark.

Saves and settings are in ux0:data/sanitarium/saves.

HD art does not work on the Vita. Leave HD.pak and HDMovies out.

To report a problem, create the file ux0:data/sanitarium/options.txt with
these two lines, play until it happens, and send log.txt from the same
folder:

--debug
--overlay=fps

Help and source code: https://github.com/xesf/sanitarium
