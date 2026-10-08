# Compila con cualquier gcc/clang que tenga SDL2 y pkg-config
# (Linux, macOS con Homebrew, Windows con MSYS2 UCRT64).

.DEFAULT_GOAL := all

CC      ?= cc
CFLAGS  ?= -std=c99 -O2 -Wall -Wextra
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)

ifeq ($(OS),Windows_NT)
# En Windows enlazamos SDL2 de forma estática: un solo .exe sin DLLs.
# Es una aplicación de ventana (-mwindows); si se lanza desde una terminal,
# main_sdl.c se engancha a ella para los mensajes de texto.
SDL_LIBS := -static $(shell pkg-config --libs --static sdl2) -lws2_32
BIN := moskva89.exe
VERIFY := moskva89_verify.exe
FUZZ := moskva89_fuzz.exe
else
SDL_LIBS := $(shell pkg-config --libs sdl2)
BIN := moskva89
VERIFY := moskva89_verify
FUZZ := moskva89_fuzz
endif

# El juego: no depende de SDL ni de la red
CORE := src/gb.c src/ppu.c src/apu.c src/rom.c src/sm83.c src/link.c \
        src/tetris.c src/audio.c src/sprites.c src/menus.c src/gameplay.c \
        src/endings.c src/multiplayer.c src/assets.c src/i18n.c
CORE_OBJ := $(CORE:src/%.c=build/%.o)

# Plataforma: ventana, controles, audio y juego en red
PLATFORM_OBJ := build/main_sdl.o build/net.o build/netplay.o build/settings.o \
                build/ui_font.o build/ui_menu.o build/icon.o

# Ícono del .exe en Windows: se genera con los datos del juego del usuario
# (moskva89 --make-icon icon.ico) y no forma parte del repositorio. Si existe,
# se incrusta; si no, el .exe queda con el ícono genérico.
ifeq ($(OS),Windows_NT)
ifneq ($(wildcard icon.ico),)
PLATFORM_OBJ += build/icon_res.o
build/icon_res.o: icon.ico | build
	echo '1 ICON "icon.ico"' > build/icon.rc
	windres --include-dir=. build/icon.rc -O coff -o $@
endif
endif

all: $(BIN) $(VERIFY) $(FUZZ)

$(BIN): $(CORE_OBJ) $(PLATFORM_OBJ)
	$(CC) -o $@ $^ $(SDL_LIBS)

# Verificador contra la ROM original; no usa SDL
$(VERIFY): $(CORE_OBJ) build/refgb.o build/verify.o
	$(CC) -o $@ $^

# Prueba diferencial por estado: port contra ROM en el núcleo SM83
$(FUZZ): $(CORE_OBJ) build/fuzz.o
	$(CC) -o $@ $^

# Solo la capa de plataforma ve SDL (en Windows redefine main)
build/ui_%.o: src/ui_%.c src/*.h | build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c -o $@ $<

build/main_sdl.o: src/main_sdl.c src/*.h | build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c -o $@ $<

build/%.o: src/%.c src/*.h | build
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

clean:
	rm -rf build $(BIN) $(VERIFY) $(FUZZ)

.PHONY: all clean
