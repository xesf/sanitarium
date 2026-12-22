# sources.mk - the engine sources every platform builds, relative to the
# repository root. Each platform target adds its own backend from
# src/platforms/.

ENGINE_SRC := \
	src/main.c \
	src/release.c \
	src/resource.c \
	src/graphic.c \
	src/screen.c \
	src/extension.c \
	src/extension_shots.c \
	src/hd.c \
	src/hdpack.c \
	src/hdmovie.c \
	src/jpeg.c \
	src/game.c \
	src/scene.c \
	src/polygon.c \
	src/world.c \
	src/actor.c \
	src/walk.c \
	src/route.c \
	src/script.c \
	src/sound.c \
	src/clip.c \
	src/unity.c \
	src/fsb.c \
	src/vorbis.c \
	src/speech.c \
	src/encounter.c \
	src/savegame.c \
	src/menu.c \
	src/config.c \
	src/chapters/chapter.c \
	src/chapters/chapter1.c \
	src/chapters/chapter2.c \
	src/chapters/chapter3.c \
	src/chapters/chapter4.c \
	src/chapters/chapter5.c \
	src/chapters/chapter6.c \
	src/chapters/chapter7.c \
	src/chapters/chapter8.c \
	src/chapters/chapter9.c \
	src/chapters/chapter10.c \
	src/chapters/chapter11.c \
	src/chapters/chapter12.c \
	src/chapters/chapter13.c \
	src/puzzles/boards.c \
	src/puzzles/clock.c \
	src/puzzles/fisherman.c \
	src/puzzles/hivecontrol.c \
	src/puzzles/hivemachine.c \
	src/puzzles/lock.c \
	src/puzzles/morguedoor.c \
	src/puzzles/pipes.c \
	src/puzzles/puzzle.c \
	src/puzzles/tictactoe.c \
	src/puzzles/timemachine.c \
	src/puzzles/vcr.c \
	src/puzzles/wheel.c \
	src/puzzles/writings.c \
	src/smacker.c \
	src/webm.c \
	src/vp8.c \
	src/movie.c \
	src/text.c \
	src/cursor.c \
	src/input.c \
	src/focus.c \
	src/debug.c \
	src/walkthrough.c \
	src/walkthrough/chapter1.c \
	src/walkthrough/chapter2.c \
	src/walkthrough/chapter3.c \
	src/walkthrough/chapter4.c \
	src/walkthrough/chapter5.c \
	src/walkthrough/chapter6.c \
	src/walkthrough/chapter7.c \
	src/walkthrough/chapter8.c \
	src/walkthrough/chapter9.c \
	src/viewer.c

# Files and folders: files.c for every host, posix.c for the POSIX ones
# (macOS, Linux, iOS, Android).
POSIX_SRC := src/platforms/files.c src/platforms/posix.c
