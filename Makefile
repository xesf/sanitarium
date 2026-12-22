# sanitarium - a reimplementation of the Sanitarium engine in C99
#
# The engine is plain C99 with no third party code. Each host has a backend
# in src/platforms/ that uses only the libraries of its system.
#
#   make            the host's own build (macOS or Linux): ./sanitarium
#   make run        build and run the scene viewer
#   make shots      render every scene into build/shots (4:3 view, 16:10, 16:9)
#   make clean
#   make app        macOS: build/macos/Sanitarium.app
#
#   make linux      the Linux x86_64 (Steam Deck) build, in Docker
#   make deck-install DECK=<host> [DATA=1]
#
#   make windows    the Windows x86_64 build, with mingw-w64
#   make windows32  the same for 32 bit Windows
#
#   make ios        iPhone and iPad: build/ios/sanitarium.ipa, not signed
#   make ios-sim    the same app for the simulator
#   make vita       PlayStation Vita: build/vita/sanitarium.vpk, with VitaSDK
#   make vita-test  its own code checked on this computer
#
# Other platforms (web, ...) get their own targets as their backends are
# written; see docs/platforms.md.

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
# MACOS_ARCHS="arm64 x86_64" builds for both kinds of Mac.
MACOS_ARCHS ?=
MACOS_MIN := -mmacosx-version-min=11.0 $(foreach a,$(MACOS_ARCHS),-arch $(a))
CFLAGS    := $(DEFS) -std=c99 -pedantic $(WARN) -g -O2 -Isrc $(MACOS_MIN)
OBJCFLAGS := $(DEFS) -fobjc-arc $(WARN) -g -O2 -Isrc $(MACOS_MIN)
HOST_SRC  := src/platforms/macos.m src/platforms/apple.m $(POSIX_SRC)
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
else ifeq ($(PLATFORM),windows)
# Win32, GDI, WASAPI and waveOut, XInput loaded at run time; windows.c has
# main() and calls main.c's. windows_compat.h, before every file, gives
# the C library's calls UTF-8 paths. The C library is msvcrt.dll, which
# every Windows has: Windows 7 does not come with the newer UCRT, the
# default of some builds of mingw-w64.
WIN_ARCH  ?= x86_64
WIN_CROSS ?= $(WIN_ARCH)-w64-mingw32-
CC        := $(WIN_CROSS)gcc
WINDRES   := $(WIN_CROSS)windres
WIN_CRT   := $(shell $(CC) -mcrtdll=msvcrt-os -E -x c /dev/null > /dev/null 2>&1 && echo -mcrtdll=msvcrt-os)
# 32 bit: SSE2, for the same floats as elsewhere, and the stack aligned
# for it in what the system calls back.
WIN_FLAGS := $(WIN_CRT) $(if $(filter i686,$(WIN_ARCH)),-msse2 -mfpmath=sse -mstackrealign)
CFLAGS    := $(DEFS) $(WIN_FLAGS) -std=c99 -pedantic $(WARN) -Wno-format-truncation -g -O2 -Isrc \
             -D_WIN32_WINNT=0x0601 -DUNICODE -D__USE_MINGW_ANSI_STDIO=1 -include platforms/windows_compat.h
HOST_SRC  := src/platforms/windows.c src/platforms/windows_files.c src/platforms/windows_sound.c \
             src/platforms/scale.c src/platforms/files.c
LDFLAGS   := $(WIN_FLAGS) -static -mwindows -s -lgdi32 -lole32 -lwinmm -lshell32 -ladvapi32
HOST_OBJ  := $(BUILD)/sanitarium.res.o
$(BUILD)/main.o: CFLAGS += -Dmain=san_main

# The icon: ours (platforms/windows/, drawn by tools/windows_icon.py), or
# cut from the owner's game data when it is there, into build/ only.
# WINDOWS_ICON=default keeps the drawn one.
WINDOWS_ICON_DATA ?= data
WINDOWS_ICON ?= $(if $(wildcard $(WINDOWS_ICON_DATA)/RES.001 $(WINDOWS_ICON_DATA)/res.001),data,default)
ifeq ($(WINDOWS_ICON),data)
ICON_FILE := $(BUILD)/sanitarium.ico
$(ICON_FILE): tools/windows_icon.py tools/android_icon.py
	@mkdir -p $(dir $@)
	python3 -B tools/windows_icon.py data --data $(WINDOWS_ICON_DATA) --out $@
else
ICON_FILE := platforms/windows/sanitarium.ico
endif

$(HOST_OBJ): platforms/windows/sanitarium.rc platforms/windows/sanitarium.manifest $(ICON_FILE) VERSION
	@mkdir -p $(dir $@)
	@printf '#define SAN_RC_VERSION %s\n#define SAN_RC_VERSION_STRING "%s"\n#define SAN_RC_ICON "%s"\n' \
	    "$$(echo $(VERSION) | sed 's/^v//; s/[^0-9.].*//' | awk -F. '{ printf "%d,%d,%d,0", $$1, $$2, $$3 }')" \
	    "$(VERSION)" "$(ICON_FILE)" > $(dir $@)version.h
	$(WINDRES) -I$(dir $@) -Iplatforms/windows $< $@
else ifeq ($(PLATFORM),ios)
# UIKit, Metal, GameController, AudioToolbox; ios.m has main() and calls
# main.c's. The iOS SDK comes only with Xcode: when the command line tools
# are the ones selected (xcode-select), Xcode.app is used all the same.
IOS_SDK   ?= iphoneos
IOS_ARCH  ?= arm64
IOS_MIN   := 15.0
ifeq ($(shell xcrun --sdk $(IOS_SDK) --show-sdk-path 2> /dev/null),)
export DEVELOPER_DIR := /Applications/Xcode.app/Contents/Developer
endif
IOS_FLAGS := -target $(IOS_ARCH)-apple-ios$(IOS_MIN)$(if $(filter iphonesimulator,$(IOS_SDK)),-simulator) \
             -isysroot $(shell DEVELOPER_DIR=$(DEVELOPER_DIR) xcrun --sdk $(IOS_SDK) --show-sdk-path)
CC        := xcrun --sdk $(IOS_SDK) clang
CFLAGS    := $(DEFS) $(IOS_FLAGS) -std=c99 -pedantic $(WARN) -g -O2 -Isrc
OBJCFLAGS := $(DEFS) $(IOS_FLAGS) -fobjc-arc $(WARN) -g -O2 -Isrc
HOST_SRC  := src/platforms/ios.m src/platforms/apple.m src/platforms/scale.c $(POSIX_SRC)
LDFLAGS   := $(IOS_FLAGS) $(foreach f,UIKit Foundation CoreGraphics QuartzCore Metal GameController AVFoundation AudioToolbox,-framework $(f))
$(BUILD)/main.o: CFLAGS += -Dmain=san_main
else
$(error No backend for $(HOST) yet. See docs/platforms.md)
endif

OBJ := $(patsubst src/%.c,$(BUILD)/%.o,$(patsubst src/%.m,$(BUILD)/%.o,$(ENGINE_SRC) $(HOST_SRC))) $(HOST_OBJ)
HEADERS := $(wildcard src/*.h src/chapters/*.h src/puzzles/*.h src/platforms/*.h)

.PHONY: all clean run shots
.DEFAULT_GOAL := all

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

# PlayStation Vita and PS TV: build/vita/sanitarium.vpk, with VitaSDK
# (platforms/vita/CMakeLists.txt). vita-test checks the backend's own code
# (the scaler, the sound's rate, the buttons, ...) on this computer.
VITASDK ?= $(HOME)/vitasdk

.PHONY: vita vita-test
vita:
	VITASDK=$(VITASDK) PATH="$(VITASDK)/bin:$$PATH" cmake -S platforms/vita -B $(BUILD)/vita \
	    -DCMAKE_BUILD_TYPE=Release -DSAN_VERSION="$(VERSION)"
	VITASDK=$(VITASDK) PATH="$(VITASDK)/bin:$$PATH" cmake --build $(BUILD)/vita --parallel

vita-test:
	@mkdir -p $(BUILD)/vita-test
	for d in "" -DVITA_PLAIN_C; do \
	    $(CC) $$d $(DEFS) -std=c99 -pedantic $(WARN) -g -O2 -Isrc platforms/vita/test_core.c \
	        src/platforms/vita_core.c src/platforms/scale.c -lm -o $(BUILD)/vita-test/test_core \
	    && $(BUILD)/vita-test/test_core || exit 1; \
	done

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

# macOS: build/macos/Sanitarium.app, signed for this computer only ("ad
# hoc"), with our own icon.
APP := $(BUILD)/macos/Sanitarium.app

.PHONY: app
app:
	@$(MAKE) BUILD=$(BUILD)/macos/obj TARGET=$(BUILD)/macos/sanitarium MACOS_ARCHS="$(MACOS_ARCHS)" all
	rm -rf $(APP)
	mkdir -p $(APP)/Contents/MacOS $(APP)/Contents/Resources
	sed 's/>VERSION</>$(VERSION)</' platforms/macos/Info.plist > $(APP)/Contents/Info.plist
	cp $(BUILD)/macos/sanitarium $(APP)/Contents/MacOS/
	cp platforms/macos/sanitarium.icns $(APP)/Contents/Resources/
	codesign --force --sign - $(APP)

# Windows 7 and later, from any host with mingw-w64 (macOS: brew install
# mingw-w64; Debian: gcc-mingw-w64): one program with no DLLs beyond the
# system's. windows32 is the same for 32 bit systems. See
# docs/platforms.md.
.PHONY: windows windows32
windows:
	@$(MAKE) PLATFORM=windows WIN_ARCH=x86_64 VERSION="$(VERSION)" BUILD=$(BUILD)/windows/x86_64 \
	    TARGET=$(BUILD)/windows/sanitarium.exe all

windows32:
	@$(MAKE) PLATFORM=windows WIN_ARCH=i686 VERSION="$(VERSION)" BUILD=$(BUILD)/windows/i686 \
	    TARGET=$(BUILD)/windows/sanitarium-x86.exe all

# iPhone and iPad, on a Mac with Xcode: an app bundle with no Xcode
# project, in an .ipa that is not signed (the program that installs it
# signs it), or for the simulator. See docs/platforms.md.
define ios_app
	@$(MAKE) PLATFORM=ios IOS_SDK=$(2) IOS_ARCH=$(3) VERSION="$(VERSION)" BUILD=$(BUILD)/$(1)/obj \
	    TARGET=$(BUILD)/$(1)/sanitarium all
	rm -rf $(BUILD)/$(1)/Payload
	mkdir -p $(BUILD)/$(1)/Payload/Sanitarium.app
	sed 's/>VERSION</>$(VERSION)</; s/>PLATFORM</>$(4)</' platforms/ios/Info.plist \
	    > $(BUILD)/$(1)/Payload/Sanitarium.app/Info.plist
	cp platforms/ios/*.png $(BUILD)/$(1)/Payload/Sanitarium.app/
	strip -S -x -o $(BUILD)/$(1)/Payload/Sanitarium.app/sanitarium $(BUILD)/$(1)/sanitarium
endef

.PHONY: ios ios-sim
ios:
	$(call ios_app,ios,iphoneos,arm64,iPhoneOS)
	rm -f $(BUILD)/ios/sanitarium.ipa
	cd $(BUILD)/ios && zip -qryX sanitarium.ipa Payload

ios-sim:
	$(call ios_app,ios-sim,iphonesimulator,$(shell uname -m),iPhoneSimulator)
	codesign --force --sign - $(BUILD)/ios-sim/Payload/Sanitarium.app

clean:
	rm -rf $(BUILD) $(TARGET)
