# sanitarium - a reimplementation of the Sanitarium engine in C99
#
# The engine is plain C99 with no third party code. Each host has a backend
# in src/platforms/ that uses only the libraries of its system.
#
#   make            the host's own build (macOS for now): ./sanitarium
#   make run        build and run the scene viewer
#   make shots      render every scene into build/shots (4:3 view, 16:10, 16:9)
#   make clean
#
#   make linux      the Linux x86_64 (Steam Deck) build, in Docker
#   make deck-install DECK=<host> [DATA=1]
#
# Other platforms (Windows, iOS, web, ...) get their own
# targets as their backends are written; see docs/platforms.md.

include sources.mk

VERSION := $(shell cat VERSION 2>/dev/null || echo dev)
TARGET  := sanitarium
BUILD   := build

HOST := $(shell uname -s)
ifeq ($(HOST),Darwin)
PLATFORM ?= macos
else ifeq ($(HOST),Linux)
PLATFORM ?= linux
else
PLATFORM ?= unsupported
endif

WARN := -Wall -Wextra -Wno-unused-parameter
DEFS := -DSAN_VERSION='"$(VERSION)"'

ifeq ($(PLATFORM),macos)
CC        := clang
MACOS_MIN := -mmacosx-version-min=11.0
CFLAGS    := $(DEFS) -std=c99 -pedantic $(WARN) -g -O2 -Isrc $(MACOS_MIN)
OBJCFLAGS := $(DEFS) -fobjc-arc $(WARN) -g -O2 -Isrc $(MACOS_MIN)
HOST_SRC  := src/platforms/macos.m $(POSIX_SRC)
LDFLAGS   := $(MACOS_MIN) -framework AppKit -framework CoreGraphics -framework GameController -framework AudioToolbox
else ifeq ($(PLATFORM),linux)
# X11 with XShm, ALSA, evdev; linux.c has main() and calls main.c's.
# glibc shows POSIX (setenv) to -std=c99 only when asked. gcc's
# -Wformat-truncation guesses at snprintf into fixed buffers, which the
# engine truncates on purpose.
CC        := gcc
CFLAGS    := $(DEFS) -std=c99 -pedantic $(WARN) -Wno-format-truncation -D_POSIX_C_SOURCE=200809L \
             -g -O2 -Isrc -pthread
HOST_SRC  := src/platforms/linux.c src/platforms/linux_pads.c src/platforms/scale.c $(POSIX_SRC)
LDFLAGS   := -pthread -lXext -lX11 -lasound -lm
$(BUILD)/main.o: CFLAGS += -Dmain=san_main
else
$(error No backend for $(HOST) yet. See docs/platforms.md)
endif

OBJ := $(patsubst src/%.c,$(BUILD)/%.o,$(patsubst src/%.m,$(BUILD)/%.o,$(ENGINE_SRC) $(HOST_SRC)))
HEADERS := $(wildcard src/*.h src/chapters/*.h src/puzzles/*.h src/platforms/*.h)

.PHONY: all clean run shots

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) $(LDFLAGS) -o $@

$(BUILD)/%.o: src/%.c $(HEADERS) VERSION
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.m $(HEADERS) VERSION
	@mkdir -p $(dir $@)
	$(CC) $(OBJCFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

# Every scene background, centred, and every menu screen, in the 4:3 view,
# 16:10 and 16:9: a check of the resource, graphic, palette and screen code
# without opening a window.
# The shots use an empty save folder of their own: not the player's
# saves, which would change the load, save and delete screens.
shots: export SANITARIUM_SAVE_DIR = $(abspath $(BUILD)/shots-saves)
# Nor extension art (data/Extension.pak): the shots show the black sides.
shots: export SANITARIUM_EXTENSION = $(abspath $(BUILD)/shots-no-extension.pak)
# Nor the HD pack (data/HD.pak): the shots are the 8 bit frame.
shots: export SANITARIUM_HD = $(abspath $(BUILD)/shots-no-hd.pak)
shots: $(TARGET)
	@rm -rf $(BUILD)/shots-saves && mkdir -p $(BUILD)/shots $(BUILD)/shots-saves
	@for s in 5 6 7 8 9 10 11 12 13 14 15 16 17; do \
	    ./$(TARGET) --scene=$$s --letterbox \
	        --shot=$(BUILD)/shots/scene$$s-4x3.ppm > /dev/null || exit 1; \
	    for a in 16:10 16:9; do \
	        ./$(TARGET) --scene=$$s --aspect=$$a \
	            --shot=$(BUILD)/shots/scene$$s-$$(echo $$a | tr : x).ppm > /dev/null || exit 1; \
	    done; \
	done
	@for m in main new load save delete movies quit text audio settings keyboard return credits; do \
	    ./$(TARGET) --menu=$$m --direct --time=600 --letterbox \
	        --shot=$(BUILD)/shots/menu-$$m-4x3.ppm > /dev/null || exit 1; \
	    for a in 16:10 16:9; do \
	        ./$(TARGET) --menu=$$m --direct --time=600 --aspect=$$a \
	            --shot=$(BUILD)/shots/menu-$$m-$$(echo $$a | tr : x).ppm > /dev/null || exit 1; \
	    done; \
	done
	@echo "shots in $(BUILD)/shots"

# Android: build/android/sanitarium.apk (arm64-v8a, armeabi-v7a, x86_64),
# with the SDK's NDK and build-tools, no Gradle; see docs/platforms.md.
# android-install installs it on the device adb sees; android-data copies
# the game's files (data/) to the app's folder there. ADB_SERIAL picks a
# device when more than one is connected.
ADB := adb $(if $(ADB_SERIAL),-s $(ADB_SERIAL))
ANDROID_DATA := /sdcard/Android/data/io.github.xesf.sanitarium/files

.PHONY: android android-install android-data
android:
	sh platforms/android/build.sh $(VERSION)

android-install: android
	$(ADB) install -r $(BUILD)/android/sanitarium.apk

android-data:
	$(ADB) shell mkdir -p $(ANDROID_DATA)
	$(ADB) push data/. $(ANDROID_DATA)/

# Linux x86_64 (the Steam Deck), built from any host with Docker in a
# Debian 12 container: build/linux/sanitarium. deck-install copies it
# with its launcher to ~/Games/sanitarium on DECK (an ssh host); DATA=1
# copies data/ too. See docs/platforms.md.
DECK_DIR := Games/sanitarium

.PHONY: linux linux-image deck-install
linux:
	sh platforms/linux/build.sh $(VERSION)

deck-install: linux
	@test -n "$(DECK)" || { echo "usage: make deck-install DECK=<ssh host> [DATA=1]"; exit 2; }
	ssh $(DECK) mkdir -p $(DECK_DIR)
	rsync -av --progress $(BUILD)/linux/sanitarium platforms/linux/sanitarium.sh $(DECK):$(DECK_DIR)/
	$(if $(filter 1,$(DATA)),rsync -av --progress data/ $(DECK):$(DECK_DIR)/data/)

clean:
	rm -rf $(BUILD) $(TARGET)
