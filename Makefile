CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++20 -Wall -Wextra -Werror
LDFLAGS  ?= -s
PREFIX   ?= /usr

PW_CFLAGS   := $(shell pkg-config --cflags libpipewire-0.3)
PW_LIBS     := $(shell pkg-config --libs libpipewire-0.3)
NC_CFLAGS   := $(shell pkg-config --cflags ncursesw)
NC_LIBS     := $(shell pkg-config --libs ncursesw)
QT_CFLAGS   := $(shell pkg-config --cflags Qt6Widgets Qt6Network)
QT_LIBS     := $(shell pkg-config --libs Qt6Widgets Qt6Network)

.PHONY: all cli tray clean install

all: build/x1audio build/x1audio-tray

cli: build/x1audio

tray: build/x1audio-tray

build:
	mkdir -p build

build/x1audio: src/x1audio.cpp src/x1audio_core.hpp | build
	$(CXX) $(CXXFLAGS) -Isrc $(PW_CFLAGS) $(NC_CFLAGS) src/x1audio.cpp -o $@ $(PW_LIBS) $(NC_LIBS) $(LDFLAGS)

build/x1audio-tray: src/x1audio_tray.cpp src/x1audio_core.hpp | build
	$(CXX) $(CXXFLAGS) -fPIC -Isrc $(PW_CFLAGS) $(QT_CFLAGS) src/x1audio_tray.cpp -o $@ $(PW_LIBS) $(QT_LIBS) $(LDFLAGS)

install: all
	install -Dm755 build/x1audio "$(DESTDIR)$(PREFIX)/bin/x1audio"
	install -Dm755 build/x1audio-tray "$(DESTDIR)$(PREFIX)/bin/x1audio-tray"
	install -Dm644 config/X1C13_Audio.conf "$(DESTDIR)$(PREFIX)/share/x1c13-smartaudio/X1C13_Audio.conf"
	install -Dm644 assets/x1audio.svg "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/x1audio.svg"
	install -Dm644 LICENSE "$(DESTDIR)$(PREFIX)/share/licenses/x1c13-smartaudio/LICENSE"
	install -Dm644 README.md "$(DESTDIR)$(PREFIX)/share/doc/x1c13-smartaudio/README.md"
	install -Dm644 docs/ARCHITECTURE.md "$(DESTDIR)$(PREFIX)/share/doc/x1c13-smartaudio/ARCHITECTURE.md"

clean:
	rm -rf build
