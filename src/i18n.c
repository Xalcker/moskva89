#include "i18n.h"

#include <string.h>

static Language current = LANG_ES;

/* [frase][idioma]: español, inglés */
static const char *const texts[T_COUNT][LANG_COUNT] = {
    [T_MENU_GAME]     = { "Juego", "Game" },
    [T_MENU_NET]      = { "Red", "Network" },
    [T_MENU_VIDEO]    = { "Video", "Video" },
    [T_MENU_AUDIO]    = { "Audio", "Audio" },
    [T_MENU_LANGUAGE] = { "Idioma", "Language" },
    [T_MENU_HELP]     = { "Ayuda", "Help" },

    [T_RESET]          = { "Reiniciar", "Reset" },
    [T_PAUSE]          = { "Pausa", "Pause" },
    [T_SAVE_SCORES]    = { "Guardar récords", "Save high scores" },
    [T_CLEAR_SCORES]   = { "Borrar récords…", "Clear high scores…" },
    [T_ONE_PLAYER]     = { "Un jugador", "One player" },
    [T_TWO_PLAYERS]    = { "Dos jugadores en esta PC", "Two players on this PC" },
    [T_QUIT]           = { "Salir", "Quit" },
    [T_NET_HOST]       = { "Crear partida…", "Host game…" },
    [T_NET_JOIN]       = { "Unirse a partida…", "Join game…" },
    [T_NET_LEAVE]      = { "Desconectar", "Disconnect" },
    [T_DELAY_FMT]      = { "Retraso: %d cuadros", "Delay: %d frames" },
    [T_PALETTE_DMG]    = { "Verde (DMG)", "Green (DMG)" },
    [T_PALETTE_POCKET] = { "Game Boy Pocket", "Game Boy Pocket" },
    [T_PALETTE_GRAY]   = { "Grises", "Grayscale" },
    [T_SIZE_FMT]       = { "Tamaño ×%d", "Size ×%d" },
    [T_FULLSCREEN]     = { "Pantalla completa", "Full screen" },
    [T_SOUND]          = { "Sonido", "Sound" },
    [T_VOLUME_FMT]     = { "Volumen %d%%", "Volume %d%%" },
    [T_HELP_CONTROLS]  = { "Controles…", "Controls…" },
    [T_HELP_ASSETS]    = { "Datos del juego…", "Game data…" },
    [T_ABOUT]          = { "Acerca de…", "About…" },

    [T_OK]     = { "Aceptar", "OK" },
    [T_CANCEL] = { "Cancelar", "Cancel" },

    [T_CONTROLS_TEXT] = {
        "Un jugador o en red:\n"
        "  Cruceta: flechas     A: X     B: Z\n"
        "  Start: Enter         Select: Shift derecho\n"
        "\n"
        "Dos jugadores en esta PC:\n"
        "  Jugador 1: W A S D, A = G, B = F,\n"
        "             Start = E, Select = Q\n"
        "  Jugador 2: flechas, A = M, B = N,\n"
        "             Start = Enter, Select = Shift der.\n"
        "Con dos controles: uno para cada jugador.\n"
        "\n"
        "Alt o F10: menús     P: pausa\n"
        "Ctrl+R: reiniciar    F11: pantalla completa\n"
        "Ctrl+M: sonido       F2: cambiar paleta",

        "One player or network:\n"
        "  D-pad: arrows        A: X     B: Z\n"
        "  Start: Enter         Select: right Shift\n"
        "\n"
        "Two players on this PC:\n"
        "  Player 1: W A S D, A = G, B = F,\n"
        "            Start = E, Select = Q\n"
        "  Player 2: arrows, A = M, B = N,\n"
        "            Start = Enter, Select = right Shift\n"
        "With two controllers: one for each player.\n"
        "\n"
        "Alt or F10: menus    P: pause\n"
        "Ctrl+R: reset        F11: full screen\n"
        "Ctrl+M: sound        F2: change palette",
    },
    [T_ASSETS_TITLE] = { "Datos del juego", "Game data" },
    [T_ASSETS_TEXT_FMT] = {
        "Los gráficos, la música y los datos del juego\n"
        "se leen de la carpeta:\n"
        "  %s\n"
        "\n"
        "Se extrajeron de tu ROM la primera vez; ya no\n"
        "hace falta la ROM. Los BMP de gfx/ se pueden\n"
        "editar (4 tonos de gris). Para volver a\n"
        "extraerlos: %s --extract ruta/rom.gb",

        "Graphics, music and game data are read\n"
        "from the folder:\n"
        "  %s\n"
        "\n"
        "They were extracted from your ROM the first\n"
        "time; the ROM is no longer needed. The BMP\n"
        "files in gfx/ can be edited (4 gray shades).\n"
        "To extract again: %s --extract path/rom.gb",
    },
    [T_EXTRACTED_TEXT_FMT] = {
        "Se extrajeron los gráficos, la música y los\n"
        "datos del juego en:\n  %s\n\n"
        "A partir de ahora ya no hace falta la ROM.",

        "Graphics, music and game data were\n"
        "extracted to:\n  %s\n\n"
        "From now on the ROM is no longer needed.",
    },
    [T_ABOUT_TEXT_FMT] = {
        "%s: Tetris de Game Boy en C portable\n"
        "\n"
        "Port rutina por rutina de Tetris (JUE) (V1.1),\n"
        "a partir del desensamblado kaspermeerts/tetris.\n"
        "Verificado byte por byte contra la ROM original.\n"
        "\n"
        "Tetris es marca de The Tetris Company. Este\n"
        "programa no incluye datos del juego: usa los\n"
        "extraídos de tu propia ROM.",

        "%s: Game Boy Tetris in portable C\n"
        "\n"
        "A routine-by-routine port of Tetris (JUE) (V1.1),\n"
        "based on the kaspermeerts/tetris disassembly.\n"
        "Verified byte by byte against the original ROM.\n"
        "\n"
        "Tetris is a trademark of The Tetris Company.\n"
        "This program contains no game data: it uses\n"
        "the data extracted from your own ROM.",
    },
    [T_CLEAR_SCORES_TITLE] = { "Borrar récords", "Clear high scores" },
    [T_CLEAR_SCORES_TEXT] = {
        "¿Borrar todas las tablas de récords?\n"
        "Tipo A y Tipo B, en todos los niveles y alturas.",
        "Clear all the high score tables?\n"
        "A-Type and B-Type, every level and height.",
    },
    [T_NET_TITLE]       = { "Red", "Network" },
    [T_HOST_FAILED_FMT] = { "No se pudo crear la partida:\n%s", "Could not host the game:\n%s" },
    [T_HOST_WAIT_FMT] = {
        "Esperando al jugador 2…\n\n"
        "Puerto: %d\n"
        "Tu dirección: %s\n\n"
        "El otro jugador elige Red > Unirse a partida\n"
        "y escribe tu dirección.\n"
        "En esta misma PC: 127.0.0.1",

        "Waiting for player 2…\n\n"
        "Port: %d\n"
        "Your address: %s\n\n"
        "The other player chooses Network > Join game\n"
        "and types your address.\n"
        "On this same PC: 127.0.0.1",
    },
    [T_UNKNOWN_ADDRESS] = { "(no se pudo averiguar)", "(unknown)" },
    [T_JOIN_PROMPT]     = { "Dirección del anfitrión (IP o IP:puerto):", "Host address (IP or IP:port):" },
    [T_JOIN_WAIT]       = { "Conectado. Esperando al anfitrión…", "Connected. Waiting for the host…" },
    [T_JOIN_FAILED_FMT] = { "No se pudo conectar:\n%s", "Could not connect:\n%s" },

    [T_TITLE_PAUSED]       = { "en pausa", "paused" },
    [T_TITLE_TWO_PLAYERS]  = { "2 jugadores", "2 players" },
    [T_TITLE_NET_FMT]      = { "en red - %s (retraso %d)", "network - %s (delay %d)" },
    [T_TITLE_DESYNC]       = { "en red - DESINCRONIZADO", "network - OUT OF SYNC" },
    [T_TITLE_UNPORTED_FMT] = { "sin portar: %s", "not ported: %s" },

    [T_NEED_ROM_FMT] = {
        "La primera vez se necesita la ROM para extraer los\n"
        "gráficos y la música (después ya no).\n\n%s",
        "The ROM is needed the first time to extract the\n"
        "graphics and music (not afterwards).\n\n%s",
    },
    [T_EXTRACT_FAILED_FMT] = { "No se pudieron extraer los assets:\n%s", "Could not extract the assets:\n%s" },
    [T_LOAD_FAILED_FMT] = {
        "No se pudieron cargar los assets:\n%s\n\n"
        "Para volver a extraerlos: %s --extract ruta/rom.gb",
        "Could not load the assets:\n%s\n\n"
        "To extract them again: %s --extract path/rom.gb",
    },
    [T_UNKNOWN_OPTION_FMT]    = { "Opción desconocida: %s", "Unknown option: %s" },
    [T_BAD_DELAY]             = { "--delay debe estar entre 1 y 30", "--delay must be between 1 and 30" },
    [T_EXTRACTED_CONSOLE_FMT] = { "Assets extraídos en %s", "Assets extracted to %s" },

    [T_NP_HOST_WAIT_FMT]  = { "Esperando al jugador 2 en el puerto %d…", "Waiting for player 2 on port %d…" },
    [T_NP_JOIN_WAIT]      = { "Conectado, esperando al anfitrión…", "Connected, waiting for the host…" },
    [T_NP_PEER_CONNECTED] = { "Jugador 2 conectado…", "Player 2 connected…" },
    [T_NP_CONNECTED]      = { "Conectado", "Connected" },
    [T_NP_LOST]           = { "Se perdió la conexión", "Connection lost" },
    [T_NP_PEER_LEFT]      = { "El otro jugador se desconectó", "The other player disconnected" },
    [T_NP_VERSION]        = { "El otro jugador usa una versión distinta del juego",
                              "The other player uses a different version of the game" },
    [T_NP_CONTENT]        = { "Los gráficos o datos del juego del otro jugador\nson distintos (¿assets editados?)",
                              "The other player's graphics or game data are\ndifferent (edited assets?)" },
    [T_NP_ACCEPT_ERROR]   = { "Error al aceptar la conexión", "Error accepting the connection" },
    [T_NET_WINSOCK]       = { "no se pudo iniciar Winsock", "could not start Winsock" },
    [T_NET_SOCKET]        = { "no se pudo crear el socket", "could not create the socket" },
    [T_NET_LISTEN_FMT]    = { "no se pudo escuchar en el puerto %d", "could not listen on port %d" },
    [T_NET_HOST_FMT]      = { "no se encontró el equipo '%s'", "host '%s' not found" },
    [T_NET_CONNECT_FMT]   = { "no se pudo conectar a %s:%d", "could not connect to %s:%d" },

    [T_ROM_MISSING_FMT] = {
        "No se encontró la ROM en '%s'.\n"
        "Copia tu 'Tetris (JUE) (V1.1).gb' con el nombre tetris.gb junto al\n"
        "ejecutable, o pasa la ruta como argumento.",
        "ROM not found at '%s'.\n"
        "Copy your 'Tetris (JUE) (V1.1).gb' as tetris.gb next to the\n"
        "executable, or pass its path as an argument.",
    },
    [T_ROM_SIZE_FMT] = { "'%s' no mide 32 KiB; no es una ROM de Tetris.",
                         "'%s' is not 32 KiB; it is not a Tetris ROM." },
    [T_ROM_SHA1_FMT] = {
        "La ROM no coincide con la versión soportada.\n"
        "  esperado: %s  (Tetris (JUE) (V1.1))\n"
        "  obtenido: %s",
        "The ROM does not match the supported version.\n"
        "  expected: %s  (Tetris (JUE) (V1.1))\n"
        "  found:    %s",
    },
    [T_AS_WRITE_FMT]      = { "no se pudo escribir %s", "could not write %s" },
    [T_AS_MISSING_FMT]    = { "no se encontró %s", "%s not found" },
    [T_AS_BMP_FMT]        = { "%s no es un BMP válido", "%s is not a valid BMP" },
    [T_AS_BMP_KIND_FMT]   = { "%s: solo se admiten BMP sin compresión de 8, 24 o 32 bits",
                              "%s: only uncompressed 8, 24 or 32-bit BMP files are supported" },
    [T_AS_BMP_SHORT_FMT]  = { "%s está incompleto", "%s is incomplete" },
    [T_AS_SIZE_FMT]       = { "%s debe medir %u bytes", "%s must be %u bytes long" },
    [T_AS_BMP_DIM_FMT]    = { "%s debe medir al menos %d × %d", "%s must be at least %d × %d" },
    [T_AS_NONE_FMT]       = { "no hay assets en %s", "no assets in %s" },
};

static const char *const names[LANG_COUNT] = { "Español", "English" };
static const char *const codes[LANG_COUNT] = { "es", "en" };

void i18n_set(Language lang)
{
    if (lang < LANG_COUNT) current = lang;
}

Language i18n_get(void)
{
    return current;
}

const char *tr(TextId id)
{
    const char *s = texts[id][current];
    return s ? s : texts[id][LANG_ES];
}

const char *i18n_name(Language lang)
{
    return names[lang];
}

const char *i18n_code(Language lang)
{
    return codes[lang];
}

Language i18n_from_code(const char *code)
{
    for (int i = 0; i < LANG_COUNT; i++)
        if (!strncmp(code, codes[i], 2)) return (Language)i;
    return LANG_COUNT;
}
