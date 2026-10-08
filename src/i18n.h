/*
 * Textos de la interfaz en varios idiomas. Cada frase tiene un identificador;
 * tr() devuelve su versión en el idioma actual. Los textos con %s o %d son
 * formatos para snprintf.
 */
#ifndef I18N_H
#define I18N_H

typedef enum { LANG_ES, LANG_EN, LANG_COUNT } Language;

typedef enum {
    /* Menús */
    T_MENU_GAME, T_MENU_NET, T_MENU_VIDEO, T_MENU_AUDIO, T_MENU_LANGUAGE, T_MENU_HELP,
    T_RESET, T_PAUSE, T_SAVE_SCORES, T_CLEAR_SCORES, T_ONE_PLAYER, T_TWO_PLAYERS, T_QUIT,
    T_NET_HOST, T_NET_JOIN, T_NET_LEAVE, T_DELAY_FMT,
    T_PALETTE_DMG, T_PALETTE_POCKET, T_PALETTE_GRAY, T_SIZE_FMT, T_FULLSCREEN,
    T_SOUND, T_VOLUME_FMT,
    T_HELP_CONTROLS, T_HELP_ASSETS, T_ABOUT,

    /* Botones */
    T_OK, T_CANCEL,

    /* Diálogos */
    T_CONTROLS_TEXT, T_ASSETS_TITLE, T_ASSETS_TEXT_FMT, T_EXTRACTED_TEXT_FMT,
    T_ABOUT_TEXT_FMT, T_CLEAR_SCORES_TITLE, T_CLEAR_SCORES_TEXT,
    T_NET_TITLE, T_HOST_FAILED_FMT, T_HOST_WAIT_FMT, T_UNKNOWN_ADDRESS,
    T_JOIN_PROMPT, T_JOIN_WAIT, T_JOIN_FAILED_FMT,

    /* Título de la ventana */
    T_TITLE_PAUSED, T_TITLE_TWO_PLAYERS, T_TITLE_NET_FMT, T_TITLE_DESYNC, T_TITLE_UNPORTED_FMT,

    /* Arranque */
    T_NEED_ROM_FMT, T_EXTRACT_FAILED_FMT, T_LOAD_FAILED_FMT, T_UNKNOWN_OPTION_FMT,
    T_BAD_DELAY, T_EXTRACTED_CONSOLE_FMT,

    /* Red */
    T_NP_HOST_WAIT_FMT, T_NP_JOIN_WAIT, T_NP_PEER_CONNECTED, T_NP_CONNECTED,
    T_NP_LOST, T_NP_PEER_LEFT, T_NP_VERSION, T_NP_CONTENT, T_NP_ACCEPT_ERROR,
    T_NET_WINSOCK, T_NET_SOCKET, T_NET_LISTEN_FMT, T_NET_HOST_FMT, T_NET_CONNECT_FMT,

    /* ROM y assets */
    T_ROM_MISSING_FMT, T_ROM_SIZE_FMT, T_ROM_SHA1_FMT,
    T_AS_WRITE_FMT, T_AS_MISSING_FMT, T_AS_BMP_FMT, T_AS_BMP_KIND_FMT, T_AS_BMP_SHORT_FMT,
    T_AS_SIZE_FMT, T_AS_BMP_DIM_FMT, T_AS_NONE_FMT,

    T_COUNT
} TextId;

void i18n_set(Language lang);
Language i18n_get(void);
const char *tr(TextId id);

/* Nombre del idioma en ese mismo idioma ("Español", "English") */
const char *i18n_name(Language lang);

/* Código para settings.ini ("es", "en") y su inverso (LANG_COUNT si no existe) */
const char *i18n_code(Language lang);
Language i18n_from_code(const char *code);

#endif
