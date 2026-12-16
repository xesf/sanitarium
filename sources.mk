# sources.mk - the engine sources every platform builds, relative to the
# repository root. Each platform target adds its own backend from
# src/platforms/.

ENGINE_SRC := \
	src/main.c \
	src/resource.c \
	src/graphic.c \
	src/screen.c \
	src/game.c \
	src/scene.c \
	src/polygon.c \
	src/world.c \
	src/actor.c \
	src/walk.c \
	src/script.c \
	src/sound.c \
	src/speech.c \
	src/encounter.c \
	src/chapter.c \
	src/chapter2.c \
	src/puzzle.c \
	src/puzzle_lock.c \
	src/puzzle_pipes.c \
	src/puzzle_tictactoe.c \
	src/puzzle_vcr.c \
	src/smacker.c \
	src/movie.c \
	src/text.c \
	src/cursor.c \
	src/input.c \
	src/focus.c \
	src/debug.c \
	src/viewer.c

# Shared by the POSIX hosts (macOS, Linux, iOS, Android).
POSIX_SRC := src/platforms/posix.c
