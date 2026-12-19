#!/bin/sh
# sanitarium.sh - starts the game from its folder (~/Games/sanitarium on
# the Steam Deck), with the data in data/ next to it, and keeps its
# output in sanitarium.log there. Add this script to Steam as a
# Non-Steam Game for Game Mode.
cd "$(dirname "$0")" || exit 1
exec ./sanitarium "$@" > sanitarium.log 2>&1
