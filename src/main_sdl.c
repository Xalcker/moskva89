/*
 * Capa de plataforma con SDL2: ventana con barra de menús, controles, audio,
 * juego en red y ritmo de 59.7275 Hz. El núcleo del juego (el resto de src/)
 * no depende de SDL.
 *
 * Datos del juego: la primera vez se extraen de la ROM a la carpeta assets/
 * (junto al ejecutable); después la ROM ya no hace falta.
 *
 * Uso:
 *   moskva89 [rom.gb]                      un jugador
 *   moskva89 --local2p                     dos jugadores en la misma ventana
 *   moskva89 --host [PUERTO]               en red: anfitrión (Mario)
 *   moskva89 --join EQUIPO[:PUERTO]        en red: invitado (Luigi)
 *   moskva89 --extract [rom.gb]            vuelve a extraer los assets
 *     --assets DIR   carpeta de assets      --delay N   retraso de red
 *
 * Pruebas sin ventana:
 *   moskva89 --frames N [--dump salida.bmp] [--wav salida.wav]
 *          [--key CUADRO:MASCARA ...] [--local2p [--key2 CUADRO:MASCARA ...]
 *          [--random SEMILLA [--from CUADRO]] [--trace]]
 */
#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "app.h"
#include "apu.h"
#include "assets.h"
#include "i18n.h"
#include "icon.h"
#include "net.h"
#include "netplay.h"
#include "ppu.h"
#include "rom.h"
#include "settings.h"
#include "symbols.h"
#include "tetris.h"
#include "ui_font.h"
#include "ui_menu.h"

#define GAP 4       /* separación entre las dos pantallas en dos jugadores */

typedef enum { MODE_SINGLE, MODE_LOCAL2P, MODE_NET } Mode;

typedef struct { const char *name; Uint32 shade[4]; } Palette;

static const Palette palettes[] = {
    { "Verde (DMG)",     { 0x9BBC0F, 0x8BAC0F, 0x306230, 0x0F380F } },
    { "Game Boy Pocket", { 0xC4CFA1, 0x8B956D, 0x4D533C, 0x1F1F1F } },
    { "Grises",          { 0xFFFFFF, 0xAAAAAA, 0x555555, 0x000000 } },
};
#define NUM_PALETTES (int)(sizeof palettes / sizeof palettes[0])

static int game_width(Mode mode)
{
    return mode == MODE_LOCAL2P ? 2 * SCREEN_W + GAP : SCREEN_W;
}

/* Copia el framebuffer de la consola actual a una imagen RGB de `stride` pixeles */
static void blit_screen(Uint32 *dst, int stride, const Palette *p)
{
    for (int y = 0; y < SCREEN_H; y++)
        for (int x = 0; x < SCREEN_W; x++)
            dst[y * stride + x] = 0xFF000000u | p->shade[framebuffer[y * SCREEN_W + x] & 3];
}

/* Dibuja una o dos pantallas en `rgb` (ancho total `width`) */
static void compose(Uint32 *rgb, int width, Mode mode, int view, const Palette *p)
{
    if (mode == MODE_LOCAL2P) {
        for (int i = 0; i < width * SCREEN_H; i++)
            rgb[i] = 0xFF000000u;
        for (int i = 0; i < 2; i++) {
            tetris_pair_select(i);
            blit_screen(rgb + i * (SCREEN_W + GAP), width, p);
        }
        tetris_pair_select(0);
    } else {
        if (mode == MODE_NET) tetris_pair_select(view);
        blit_screen(rgb, width, p);
    }
}

static int write_bmp(const char *path, const Uint32 *rgb, int width)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(
        (void *)rgb, width, SCREEN_H, 32, width * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return -1;
    int r = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    return r;
}

/* Audio de un cuadro: 48000 / 59.73 = ~804 muestras, con margen */
#define MAX_FRAME_SAMPLES 1024
static float audio_buf[MAX_FRAME_SAMPLES * 2];

static void write_le(FILE *f, Uint32 v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        fputc((v >> (8 * i)) & 0xFF, f);
}

static void write_wav_header(FILE *f, Uint32 frames)
{
    Uint32 data = frames * 4;
    fwrite("RIFF", 1, 4, f); write_le(f, 36 + data, 4);
    fwrite("WAVEfmt ", 1, 8, f); write_le(f, 16, 4);
    write_le(f, 1, 2); write_le(f, 2, 2);                 /* PCM, estéreo */
    write_le(f, APU_SAMPLE_RATE, 4); write_le(f, APU_SAMPLE_RATE * 4, 4);
    write_le(f, 4, 2); write_le(f, 16, 2);
    fwrite("data", 1, 4, f); write_le(f, data, 4);
}

/* ---------------------------------------------------------------------- */
/* Controles pseudoaleatorios para pruebas                                 */
/* ---------------------------------------------------------------------- */

typedef struct { Uint32 state; int remaining; u8 current; } RandomPad;

static Uint32 next_random(RandomPad *r)
{
    r->state ^= r->state << 13;
    r->state ^= r->state >> 17;
    r->state ^= r->state << 5;
    return r->state;
}

static u8 random_pad(RandomPad *r)
{
    if (r->remaining-- > 0) return r->current;
    r->remaining = (int)(next_random(r) % 40);
    Uint32 k = next_random(r) % 10;
    if (k < 5)      r->current = 0;
    else if (k < 9) r->current = (u8)(1u << (next_random(r) % 8));
    else            r->current = (u8)next_random(r);
    if ((r->current & 0x0F) == 0x0F) r->current &= ~PADF_A;    /* sin soft reset */
    if ((r->current & (PADF_LEFT | PADF_RIGHT)) == (PADF_LEFT | PADF_RIGHT)) r->current &= ~PADF_LEFT;
    if ((r->current & (PADF_UP | PADF_DOWN)) == (PADF_UP | PADF_DOWN)) r->current &= ~PADF_UP;
    return r->current;
}

/* ---------------------------------------------------------------------- */
/* Modo sin ventana                                                        */
/* ---------------------------------------------------------------------- */

typedef struct { long frame, until; unsigned mask; int player; } KeyEvent;

typedef struct {
    long frames;
    const char *dump, *wav;
    KeyEvent keys[512];
    int nkeys;
    Uint32 seed;
    long random_from;
    int trace;
} Headless;

static u8 headless_pad(const Headless *h, RandomPad *rnd, int player, long f)
{
    u8 pad = 0;
    for (int k = 0; k < h->nkeys; k++)
        if (f >= h->keys[k].frame && f <= h->keys[k].until && h->keys[k].player == player)
            pad |= (u8)h->keys[k].mask;
    if (h->seed && f >= h->random_from)
        pad |= random_pad(&rnd[player]);
    return pad;
}

/* En red sin ventana: espera los botones del otro para el cuadro `f` */
static int net_wait_inputs(Netplay *np, u32 f, u8 *p0, u8 *p1)
{
    while (!netplay_inputs(np, f, p0, p1)) {
        if (netplay_poll(np) != NETPLAY_READY) {
            fprintf(stderr, "Red: %s\n", netplay_message(np));
            return 0;
        }
        SDL_Delay(1);
    }
    return 1;
}

static int run_headless(const Headless *h, Mode mode, Netplay *np)
{
    FILE *wf = NULL;
    Uint32 wav_frames = 0;
    if (h->wav) {
        wf = fopen(h->wav, "wb");
        if (!wf) {
            fprintf(stderr, "No se pudo crear '%s'\n", h->wav);
            return 1;
        }
        write_wav_header(wf, 0);
    }

    RandomPad rnd[2] = { { h->seed, 0, 0 }, { h->seed * 2654435761u + 1, 0, 0 } };
    u8 last_state[2] = { 0xFF, 0xFF };

    for (long f = 0; f < h->frames; f++) {
        if (mode == MODE_NET) {
            int local = netplay_local_player(np);
            u32 target = (u32)f + (u32)netplay_delay(np);
            netplay_send_local(np, target, headless_pad(h, rnd, local, f));
            u8 p0, p1;
            if (!net_wait_inputs(np, (u32)f, &p0, &p1)) return 1;
            tetris_pair_run_frame(p0, p1);
            if ((f + 1) % 120 == 0)
                netplay_send_checksum(np, (u32)f + 1, tetris_pair_checksum());
            tetris_pair_select(0);
        } else if (mode == MODE_LOCAL2P) {
            tetris_pair_run_frame(headless_pad(h, rnd, 0, f), headless_pad(h, rnd, 1, f));
            tetris_pair_select(0);
        } else {
            tetris_run_frame(headless_pad(h, rnd, 0, f));
        }

        if (h->trace) {
            int pair = mode != MODE_SINGLE;
            for (int i = 0; i < (pair ? 2 : 1); i++) {
                if (pair) tetris_pair_select(i);
                u8 s = gb.hram[hGameState - 0xFF80];
                if (s != last_state[i]) {
                    printf("cuadro %6ld  consola %d  estado $%02X\n", f, i + 1, s);
                    last_state[i] = s;
                }
            }
            if (pair) tetris_pair_select(0);
        }

        int n = apu_render(audio_buf, MAX_FRAME_SAMPLES, CYCLES_PER_FRAME);
        for (int i = 0; wf && i < n * 2; i++) {
            float s = audio_buf[i];
            if (s > 1) s = 1;
            if (s < -1) s = -1;
            write_le(wf, (Uint16)(Sint16)(s * 32767), 2);
        }
        wav_frames += (Uint32)n;

        if (tetris_halted_reason() || tetris_is_hung()) break;
    }

    if (wf) {
        fseek(wf, 0, SEEK_SET);
        write_wav_header(wf, wav_frames);
        fclose(wf);
    }

    if (tetris_halted_reason())
        fprintf(stderr, "Detenido en: %s\n", tetris_halted_reason());
    if (mode != MODE_SINGLE)
        printf("Suma de comprobación final: %08X\n", (unsigned)tetris_pair_checksum());
    if (np) {
        /* Da tiempo a que llegue la última suma del otro lado */
        for (int i = 0; i < 200; i++) {
            netplay_poll(np);
            SDL_Delay(1);
        }
        printf("%s\n", netplay_desynced(np) ? "DESINCRONIZADO" : "Sin desincronización");
    }
    if (h->dump) {
        int width = game_width(mode);
        static Uint32 rgb[(2 * SCREEN_W + GAP) * SCREEN_H];
        compose(rgb, width, mode, 0, &palettes[2]);
        if (write_bmp(h->dump, rgb, width) != 0) {
            fprintf(stderr, "No se pudo escribir '%s': %s\n", h->dump, SDL_GetError());
            return 1;
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Controles                                                               */
/* ---------------------------------------------------------------------- */

typedef struct {
    SDL_Scancode right, left, up, down, a, b, start, select, select2;
} KeyMap;

/* Un jugador o en red: flechas, X = A, Z = B, Enter, Shift derecho/Retroceso */
static const KeyMap keys_single = {
    SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,
    SDL_SCANCODE_X, SDL_SCANCODE_Z, SDL_SCANCODE_RETURN, SDL_SCANCODE_RSHIFT,
    SDL_SCANCODE_BACKSPACE,
};

/* Dos jugadores en el mismo teclado */
static const KeyMap keys_p1 = {     /* WASD, G = A, F = B, E = Start, Q = Select */
    SDL_SCANCODE_D, SDL_SCANCODE_A, SDL_SCANCODE_W, SDL_SCANCODE_S,
    SDL_SCANCODE_G, SDL_SCANCODE_F, SDL_SCANCODE_E, SDL_SCANCODE_Q,
    SDL_SCANCODE_Q,
};
static const KeyMap keys_p2 = {     /* flechas, M = A, N = B, Enter, Shift derecho */
    SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,
    SDL_SCANCODE_M, SDL_SCANCODE_N, SDL_SCANCODE_RETURN, SDL_SCANCODE_RSHIFT,
    SDL_SCANCODE_RSHIFT,
};

static u8 read_pad(const KeyMap *m, SDL_GameController *pad)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    u8 p = 0;
    if (k[m->right])  p |= PADF_RIGHT;
    if (k[m->left])   p |= PADF_LEFT;
    if (k[m->up])     p |= PADF_UP;
    if (k[m->down])   p |= PADF_DOWN;
    if (k[m->a])      p |= PADF_A;
    if (k[m->b])      p |= PADF_B;
    if (k[m->start])  p |= PADF_START;
    if (k[m->select] || k[m->select2]) p |= PADF_SELECT;

    if (pad) {
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) p |= PADF_RIGHT;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  p |= PADF_LEFT;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP))    p |= PADF_UP;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  p |= PADF_DOWN;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B))     p |= PADF_A;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A))     p |= PADF_B;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) p |= PADF_START;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK))  p |= PADF_SELECT;
    }

    /* La cruceta física no permite opuestos a la vez */
    if ((p & (PADF_LEFT | PADF_RIGHT)) == (PADF_LEFT | PADF_RIGHT)) p &= ~(PADF_LEFT | PADF_RIGHT);
    if ((p & (PADF_UP | PADF_DOWN)) == (PADF_UP | PADF_DOWN))       p &= ~(PADF_UP | PADF_DOWN);
    return p;
}

/* ---------------------------------------------------------------------- */
/* Menús                                                                   */
/* ---------------------------------------------------------------------- */

enum {
    A_NONE, A_RESET, A_PAUSE, A_MODE_SINGLE, A_MODE_LOCAL2P, A_QUIT,
    A_NET_HOST, A_NET_JOIN, A_NET_LEAVE, A_DELAY_2, A_DELAY_4, A_DELAY_6, A_DELAY_8,
    A_PALETTE_0, A_PALETTE_1, A_PALETTE_2,
    A_SCALE_1, A_SCALE_2, A_SCALE_3, A_SCALE_4, A_SCALE_5, A_SCALE_6, A_FULLSCREEN,
    A_SOUND, A_VOLUME_25, A_VOLUME_50, A_VOLUME_75, A_VOLUME_100,
    A_HELP_CONTROLS, A_HELP_ASSETS, A_ABOUT,
    A_SAVE_SCORES, A_CLEAR_SCORES,
    A_LANGUAGE_0,       /* + índice del idioma */
};

#define SEPARATOR(m, n) m[n++] = (MenuItem){ "", NULL, A_NONE, ITEM_SEPARATOR }
#define ITEM(m, n, text, key, action, kind) m[n++] = (MenuItem){ text, key, action, kind }
#define COUNT(a) (int)(sizeof a / sizeof a[0])

/* Los menús se arman con los textos del idioma actual (build_menus) */
static MenuItem menu_game[10], menu_net[8], menu_video[12], menu_audio[6];
static MenuItem menu_language[LANG_COUNT], menu_help[3];
static Menu menus[6];
static char delay_labels[4][40], size_labels[6][40], volume_labels[4][40];

/* Idioma del sistema, si es uno de los disponibles (si no, inglés) */
static Language detect_language(void)
{
    Language found = LANG_EN;
    SDL_Locale *locales = SDL_GetPreferredLocales();
    if (locales) {
        for (SDL_Locale *l = locales; l->language; l++) {
            Language lang = i18n_from_code(l->language);
            if (lang < LANG_COUNT) {
                found = lang;
                break;
            }
        }
        SDL_free(locales);
    }
    return found;
}

static void build_menus(void)
{
    int n = 0;
    ITEM(menu_game, n, tr(T_RESET), "Ctrl+R", A_RESET, ITEM_ACTION);
    ITEM(menu_game, n, tr(T_PAUSE), "P", A_PAUSE, ITEM_CHECK);
    SEPARATOR(menu_game, n);
    ITEM(menu_game, n, tr(T_SAVE_SCORES), NULL, A_SAVE_SCORES, ITEM_CHECK);
    ITEM(menu_game, n, tr(T_CLEAR_SCORES), NULL, A_CLEAR_SCORES, ITEM_ACTION);
    SEPARATOR(menu_game, n);
    ITEM(menu_game, n, tr(T_ONE_PLAYER), NULL, A_MODE_SINGLE, ITEM_RADIO);
    ITEM(menu_game, n, tr(T_TWO_PLAYERS), NULL, A_MODE_LOCAL2P, ITEM_RADIO);
    SEPARATOR(menu_game, n);
    ITEM(menu_game, n, tr(T_QUIT), "Alt+F4", A_QUIT, ITEM_ACTION);
    menus[0] = (Menu){ tr(T_MENU_GAME), menu_game, n };

    n = 0;
    ITEM(menu_net, n, tr(T_NET_HOST), NULL, A_NET_HOST, ITEM_ACTION);
    ITEM(menu_net, n, tr(T_NET_JOIN), NULL, A_NET_JOIN, ITEM_ACTION);
    ITEM(menu_net, n, tr(T_NET_LEAVE), NULL, A_NET_LEAVE, ITEM_ACTION);
    SEPARATOR(menu_net, n);
    for (int i = 0; i < 4; i++) {
        snprintf(delay_labels[i], sizeof delay_labels[i], tr(T_DELAY_FMT), 2 * (i + 1));
        ITEM(menu_net, n, delay_labels[i], NULL, A_DELAY_2 + i, ITEM_RADIO);
    }
    menus[1] = (Menu){ tr(T_MENU_NET), menu_net, n };

    n = 0;
    ITEM(menu_video, n, tr(T_PALETTE_DMG), NULL, A_PALETTE_0, ITEM_RADIO);
    ITEM(menu_video, n, tr(T_PALETTE_POCKET), NULL, A_PALETTE_1, ITEM_RADIO);
    ITEM(menu_video, n, tr(T_PALETTE_GRAY), NULL, A_PALETTE_2, ITEM_RADIO);
    SEPARATOR(menu_video, n);
    for (int i = 0; i < 6; i++) {
        snprintf(size_labels[i], sizeof size_labels[i], tr(T_SIZE_FMT), i + 1);
        ITEM(menu_video, n, size_labels[i], NULL, A_SCALE_1 + i, ITEM_RADIO);
    }
    SEPARATOR(menu_video, n);
    ITEM(menu_video, n, tr(T_FULLSCREEN), "F11", A_FULLSCREEN, ITEM_CHECK);
    menus[2] = (Menu){ tr(T_MENU_VIDEO), menu_video, n };

    n = 0;
    ITEM(menu_audio, n, tr(T_SOUND), "Ctrl+M", A_SOUND, ITEM_CHECK);
    SEPARATOR(menu_audio, n);
    for (int i = 0; i < 4; i++) {
        snprintf(volume_labels[i], sizeof volume_labels[i], tr(T_VOLUME_FMT), 25 * (i + 1));
        ITEM(menu_audio, n, volume_labels[i], NULL, A_VOLUME_25 + i, ITEM_RADIO);
    }
    menus[3] = (Menu){ tr(T_MENU_AUDIO), menu_audio, n };

    /* Cada idioma aparece con su propio nombre */
    for (int i = 0; i < LANG_COUNT; i++)
        menu_language[i] = (MenuItem){ i18n_name((Language)i), NULL, A_LANGUAGE_0 + i, ITEM_RADIO };
    menus[4] = (Menu){ tr(T_MENU_LANGUAGE), menu_language, LANG_COUNT };

    n = 0;
    ITEM(menu_help, n, tr(T_HELP_CONTROLS), "F1", A_HELP_CONTROLS, ITEM_ACTION);
    ITEM(menu_help, n, tr(T_HELP_ASSETS), NULL, A_HELP_ASSETS, ITEM_ACTION);
    ITEM(menu_help, n, tr(T_ABOUT), NULL, A_ABOUT, ITEM_ACTION);
    menus[5] = (Menu){ tr(T_MENU_HELP), menu_help, n };
}

/* ---------------------------------------------------------------------- */
/* Aplicación                                                              */
/* ---------------------------------------------------------------------- */

enum { TAG_INFO = 1, TAG_JOIN, TAG_NET_WAIT, TAG_CLEAR_SCORES };

typedef struct {
    const u8 *rom;
    Mode mode;
    Netplay *np;
    int net_started;
    u32 net_frame;
    int local;

    int paused;
    int hold_input;         /* ignorar controles hasta que se suelten */
    int fullscreen;
    int running;
    int mouse_y;
    Settings cfg;
    char settings_path[1024];
    char assets_dir[1024];
    char scores_path[1024];
    u8 scores[TETRIS_SCORES_SIZE];  /* últimos récords guardados */
    int have_scores;

    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    int tex_width;
    SDL_AudioDeviceID audio;
    SDL_GameController *pads[2];

    MenuBar bar;
    Dialog dlg;
    char title[256];
    double acc;
    Uint64 last;
} App;

static const char *ui_shot_path;    /* --ui-shot: guardar la próxima imagen */

static int ui_scale(int width)
{
    return width >= 640 ? 2 : 1;
}

/* ¿Se ve la barra? En pantalla completa, solo al acercar el ratón arriba */
static int bar_visible(const App *app)
{
    if (!app->fullscreen) return 1;
    int w, h;
    SDL_GetRendererOutputSize(app->ren, &w, &h);
    return menubar_is_open(&app->bar) || app->dlg.kind != DIALOG_NONE ||
           app->mouse_y < 2 * menubar_height(ui_scale(w));
}

static void resize_window(App *app)
{
    if (app->fullscreen) return;
    int w = game_width(app->mode) * app->cfg.scale;
    int h = SCREEN_H * app->cfg.scale + menubar_height(ui_scale(w));
    SDL_SetWindowSize(app->win, w, h);
}

static void message(App *app, const char *title, const char *text)
{
    menubar_close(&app->bar);
    dialog_open(&app->dlg, DIALOG_MESSAGE, TAG_INFO, title, text);
}

/* ---------------------------------------------------------------------- */
/* Récords guardados (mejora: el original los pierde al apagar)            */
/* ---------------------------------------------------------------------- */

#define SCORES_MAGIC "TTRS\x01"     /* firma y versión del archivo */

static void scores_load(App *app)
{
    FILE *f = fopen(app->scores_path, "rb");
    if (!f) return;
    char magic[5];
    app->have_scores = fread(magic, 1, 5, f) == 5 && !memcmp(magic, SCORES_MAGIC, 5) &&
                       fread(app->scores, 1, TETRIS_SCORES_SIZE, f) == TETRIS_SCORES_SIZE;
    fclose(f);
}

static void scores_write(App *app)
{
    FILE *f = fopen(app->scores_path, "wb");
    if (!f) return;
    fwrite(SCORES_MAGIC, 1, 5, f);
    fwrite(app->scores, 1, TETRIS_SCORES_SIZE, f);
    fclose(f);
}

/* Si las tablas cambiaron, las guarda. No mientras se escribe un nombre
 * (estado $15), para no guardar uno a medias. */
static void scores_track(App *app, int force)
{
    if (!app->cfg.save_scores || app->mode != MODE_SINGLE) return;
    if (!force && gb.hram[hGameState - 0xFF80] == 0x15) return;
    u8 now[TETRIS_SCORES_SIZE];
    tetris_get_scores(now);
    if (app->have_scores && !memcmp(now, app->scores, sizeof now)) return;
    memcpy(app->scores, now, sizeof now);
    app->have_scores = 1;
    scores_write(app);
}

static void power_on(App *app)
{
    if (app->mode == MODE_SINGLE) {
        /* Las tablas guardadas vuelven en cuanto Init borra la RAM */
        tetris_set_saved_scores(app->cfg.save_scores && app->have_scores ? app->scores : NULL);
        tetris_power_on(app->rom);
    } else {
        tetris_set_saved_scores(NULL);  /* el modo 2P no usa la tabla */
        tetris_pair_power_on(app->rom);
    }
    app->paused = 0;
    app->acc = 0;
}

static void set_mode(App *app, Mode mode)
{
    app->mode = mode;
    power_on(app);
    resize_window(app);
}

static void leave_net(App *app)
{
    netplay_close(app->np);
    app->np = NULL;
    app->net_started = 0;
    set_mode(app, MODE_SINGLE);
}

static void start_hosting(App *app)
{
    if (app->np) leave_net(app);
    app->np = netplay_host(app->cfg.port, app->cfg.delay, assets_checksum());
    if (!app->np) {
        char text[256];
        snprintf(text, sizeof text, tr(T_HOST_FAILED_FMT), netplay_error());
        message(app, tr(T_NET_TITLE), text);
        return;
    }
    app->mode = MODE_NET;
    app->net_started = 0;

    char ips[256], text[512];
    if (!net_local_addresses(ips, sizeof ips))
        snprintf(ips, sizeof ips, "%s", tr(T_UNKNOWN_ADDRESS));
    snprintf(text, sizeof text, tr(T_HOST_WAIT_FMT), app->cfg.port, ips);
    dialog_open(&app->dlg, DIALOG_WAIT, TAG_NET_WAIT, tr(T_NET_TITLE), text);
}

static void start_joining(App *app, const char *address)
{
    char host[128];
    int port = app->cfg.port;
    snprintf(host, sizeof host, "%s", address);
    char *colon = strrchr(host, ':');
    if (colon) {
        *colon = 0;
        port = atoi(colon + 1);
    }
    if (!host[0]) return;
    snprintf(app->cfg.last_join, sizeof app->cfg.last_join, "%s", address);

    if (app->np) leave_net(app);
    app->np = netplay_join(host, port, assets_checksum());
    if (!app->np) {
        char text[256];
        snprintf(text, sizeof text, tr(T_JOIN_FAILED_FMT), netplay_error());
        message(app, tr(T_NET_TITLE), text);
        return;
    }
    app->mode = MODE_NET;
    app->net_started = 0;
    dialog_open(&app->dlg, DIALOG_WAIT, TAG_NET_WAIT, tr(T_NET_TITLE), tr(T_JOIN_WAIT));
}

static int menu_state(void *ctx, int action, int *checked)
{
    App *app = ctx;
    int net = app->mode == MODE_NET;
    switch (action) {
    case A_RESET:          return !net;
    case A_PAUSE:          *checked = app->paused; return !net;
    case A_SAVE_SCORES:    *checked = app->cfg.save_scores; return 1;
    case A_MODE_SINGLE:    *checked = app->mode == MODE_SINGLE; return 1;
    case A_MODE_LOCAL2P:   *checked = app->mode == MODE_LOCAL2P; return 1;
    case A_NET_LEAVE:      return net;
    case A_DELAY_2: case A_DELAY_4: case A_DELAY_6: case A_DELAY_8:
        *checked = app->cfg.delay == 2 * (action - A_DELAY_2 + 1);
        return !net;
    case A_PALETTE_0: case A_PALETTE_1: case A_PALETTE_2:
        *checked = app->cfg.palette == action - A_PALETTE_0;
        return 1;
    case A_SCALE_1: case A_SCALE_2: case A_SCALE_3:
    case A_SCALE_4: case A_SCALE_5: case A_SCALE_6:
        *checked = app->cfg.scale == action - A_SCALE_1 + 1;
        return !app->fullscreen;
    case A_FULLSCREEN:     *checked = app->fullscreen; return 1;
    case A_SOUND:          *checked = app->cfg.sound; return 1;
    case A_VOLUME_25: case A_VOLUME_50: case A_VOLUME_75: case A_VOLUME_100:
        *checked = app->cfg.volume == 25 * (action - A_VOLUME_25 + 1);
        return app->cfg.sound;
    default:
        if (action >= A_LANGUAGE_0 && action < A_LANGUAGE_0 + LANG_COUNT)
            *checked = (int)i18n_get() == action - A_LANGUAGE_0;
        return 1;
    }
}

static void toggle_fullscreen(App *app)
{
    app->fullscreen = !app->fullscreen;
    SDL_SetWindowFullscreen(app->win, app->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!app->fullscreen) resize_window(app);
}

static void do_action(App *app, int action)
{
    switch (action) {
    case A_RESET:        power_on(app); break;
    case A_PAUSE:        app->paused = !app->paused; break;
    case A_MODE_SINGLE:
        if (app->np) leave_net(app);
        else if (app->mode != MODE_SINGLE) set_mode(app, MODE_SINGLE);
        break;
    case A_MODE_LOCAL2P:
        if (app->mode == MODE_LOCAL2P) break;
        if (app->np) {
            netplay_close(app->np);
            app->np = NULL;
        }
        set_mode(app, MODE_LOCAL2P);
        break;
    case A_QUIT:         app->running = 0; break;
    case A_NET_HOST:     start_hosting(app); break;
    case A_NET_JOIN:
        dialog_open(&app->dlg, DIALOG_INPUT, TAG_JOIN, tr(T_NET_TITLE), tr(T_JOIN_PROMPT));
        snprintf(app->dlg.input, sizeof app->dlg.input, "%s", app->cfg.last_join);
        break;
    case A_NET_LEAVE:    leave_net(app); break;
    case A_DELAY_2: case A_DELAY_4: case A_DELAY_6: case A_DELAY_8:
        app->cfg.delay = 2 * (action - A_DELAY_2 + 1);
        break;
    case A_PALETTE_0: case A_PALETTE_1: case A_PALETTE_2:
        app->cfg.palette = action - A_PALETTE_0;
        break;
    case A_SCALE_1: case A_SCALE_2: case A_SCALE_3:
    case A_SCALE_4: case A_SCALE_5: case A_SCALE_6:
        app->cfg.scale = action - A_SCALE_1 + 1;
        resize_window(app);
        break;
    case A_FULLSCREEN:   toggle_fullscreen(app); break;
    case A_SOUND:        app->cfg.sound = !app->cfg.sound; break;
    case A_VOLUME_25: case A_VOLUME_50: case A_VOLUME_75: case A_VOLUME_100:
        app->cfg.volume = 25 * (action - A_VOLUME_25 + 1);
        break;
    case A_HELP_CONTROLS: {
        /* El título es la opción del menú, sin los puntos suspensivos */
        char title[64];
        snprintf(title, sizeof title, "%s", tr(T_HELP_CONTROLS));
        char *dots = strstr(title, "…");
        if (dots) *dots = 0;
        message(app, title, tr(T_CONTROLS_TEXT));
        break;
    }
    case A_HELP_ASSETS: {
        char text[1400];
        snprintf(text, sizeof text, tr(T_ASSETS_TEXT_FMT), app->assets_dir, EXE_NAME);
        message(app, tr(T_ASSETS_TITLE), text);
        break;
    }
    case A_SAVE_SCORES:
        app->cfg.save_scores = !app->cfg.save_scores;
        if (app->cfg.save_scores) scores_track(app, 1);
        break;
    case A_CLEAR_SCORES:
        menubar_close(&app->bar);
        dialog_open(&app->dlg, DIALOG_CONFIRM, TAG_CLEAR_SCORES, tr(T_CLEAR_SCORES_TITLE),
                    tr(T_CLEAR_SCORES_TEXT));
        break;
    case A_ABOUT: {
        char text[1024];
        snprintf(text, sizeof text, tr(T_ABOUT_TEXT_FMT), APP_NAME);
        message(app, APP_NAME, text);
        break;
    }
    default:
        if (action >= A_LANGUAGE_0 && action < A_LANGUAGE_0 + LANG_COUNT) {
            i18n_set((Language)(action - A_LANGUAGE_0));
            snprintf(app->cfg.language, sizeof app->cfg.language, "%s", i18n_code(i18n_get()));
            build_menus();
            app->title[0] = 0;      /* que se vuelva a poner el título */
        }
        break;
    }
}

/* Atajos de teclado que no pasan por el menú */
static int shortcut(App *app, const SDL_KeyboardEvent *k)
{
    if (k->repeat) return 0;
    int ctrl = (k->keysym.mod & KMOD_CTRL) != 0;
    int alt = (k->keysym.mod & KMOD_ALT) != 0;
    switch (k->keysym.sym) {
    case SDLK_r:      if (ctrl) { do_action(app, A_RESET); return 1; } break;
    case SDLK_m:      if (ctrl) { do_action(app, A_SOUND); return 1; } break;
    case SDLK_p:      if (app->mode != MODE_NET) { do_action(app, A_PAUSE); return 1; } break;
    case SDLK_F11:    do_action(app, A_FULLSCREEN); return 1;
    case SDLK_RETURN: if (alt) { do_action(app, A_FULLSCREEN); return 1; } break;
    case SDLK_F1:     do_action(app, A_HELP_CONTROLS); return 1;
    case SDLK_F2:     app->cfg.palette = (app->cfg.palette + 1) % NUM_PALETTES; return 1;
    default: break;
    }
    return 0;
}

/* Reparte un evento entre el diálogo, la barra de menús y los atajos */
static void handle_event(App *app, SDL_Event *e)
{
    int w, h;
    SDL_GetRendererOutputSize(app->ren, &w, &h);
    int ui = ui_scale(w);

    if (e->type == SDL_QUIT) {
        app->running = 0;
        return;
    }
    if (e->type == SDL_MOUSEMOTION)
        app->mouse_y = e->motion.y;
    if (e->type == SDL_CONTROLLERDEVICEADDED) {
        for (int i = 0; i < 2; i++)
            if (!app->pads[i]) {
                app->pads[i] = SDL_GameControllerOpen(e->cdevice.which);
                break;
            }
        return;
    }

    if (app->dlg.kind != DIALOG_NONE) {
        int tag = app->dlg.tag;
        DialogResult r = dialog_event(&app->dlg, e, w, h, ui);
        if (r == DIALOG_OK && tag == TAG_JOIN)
            start_joining(app, app->dlg.input);
        if (r == DIALOG_CANCEL && tag == TAG_NET_WAIT)
            leave_net(app);
        if (r == DIALOG_OK && tag == TAG_CLEAR_SCORES) {
            memset(app->scores, 0, sizeof app->scores);
            app->have_scores = 1;
            scores_write(app);
            if (app->mode == MODE_SINGLE) tetris_clear_scores();
        }
        app->hold_input = 1;
        return;
    }

    int action = 0;
    if (bar_visible(app) && menubar_event(&app->bar, e, ui, &action)) {
        if (action) do_action(app, action);
        app->hold_input = 1;
        return;
    }
    if (e->type == SDL_KEYDOWN)
        shortcut(app, &e->key);
}

/* ¿Avanza el juego? Con un menú o diálogo abierto, o en pausa, no (salvo
 * en red, donde el otro jugador seguiría esperando) */
static int game_running(const App *app)
{
    if (app->mode == MODE_NET) return app->net_started;
    return !app->paused && !menubar_is_open(&app->bar) && app->dlg.kind == DIALOG_NONE;
}

/* Los controles se ignoran mientras se usa un menú o un diálogo */
static int input_enabled(const App *app)
{
    return !menubar_is_open(&app->bar) && app->dlg.kind == DIALOG_NONE;
}

static void queue_audio(App *app)
{
    int n = apu_render(audio_buf, MAX_FRAME_SAMPLES, CYCLES_PER_FRAME);
    if (!app->audio || !app->cfg.sound) return;
    float vol = app->cfg.volume / 100.0f;
    for (int i = 0; i < n * 2; i++) audio_buf[i] *= vol;
    /* Si el reloj del audio va más lento que el del video, la cola crece:
     * descartamos un cuadro de audio para no acumular retraso */
    const Uint32 bytes_per_frame = (Uint32)(APU_SAMPLE_RATE / FRAME_RATE) * 2 * sizeof(float);
    if (SDL_GetQueuedAudioSize(app->audio) < bytes_per_frame * 6)
        SDL_QueueAudio(app->audio, audio_buf, (Uint32)(n * 2 * sizeof(float)));
}

/* Atiende la red: inicio de la partida, desconexiones */
static void update_net(App *app)
{
    if (!app->np) return;
    NetplayStatus st = netplay_poll(app->np);
    if (!app->net_started && st == NETPLAY_READY) {
        app->dlg.kind = DIALOG_NONE;
        app->local = netplay_local_player(app->np);
        app->net_started = 1;
        app->net_frame = 0;
        tetris_set_saved_scores(NULL);
        tetris_pair_power_on(app->rom);
        app->acc = 0;
        resize_window(app);
    } else if (st == NETPLAY_CLOSED) {
        char text[256];
        snprintf(text, sizeof text, "%s", netplay_message(app->np));
        leave_net(app);
        message(app, tr(T_NET_TITLE), text);
    }
}

/* Botones de un jugador. Tras usar un menú o un diálogo se ignoran hasta que
 * se suelten todas las teclas: si no, el Enter que cerró un diálogo llegaría
 * al juego como Start. */
static u8 player_pad(App *app, const KeyMap *keys, int pad)
{
    if (!input_enabled(app)) return 0;
    u8 p = read_pad(keys, app->pads[pad]);
    if (app->hold_input) {
        if (p) return 0;
        app->hold_input = 0;
    }
    return p;
}

/* Avanza un cuadro; devuelve 0 si en red falta el botón del otro */
static int step(App *app)
{
    switch (app->mode) {
    case MODE_SINGLE:
        tetris_run_frame(player_pad(app, &keys_single, 0));
        break;
    case MODE_LOCAL2P: {
        u8 p0 = player_pad(app, &keys_p1, 0);
        u8 p1 = player_pad(app, &keys_p2, 1);
        tetris_pair_run_frame(p0, p1);
        tetris_pair_select(0);
        break;
    }
    case MODE_NET: {
        /* El botón de ahora se usa `delay` cuadros después */
        u32 target = app->net_frame + (u32)netplay_delay(app->np);
        if (!netplay_has_local(app->np, target))
            netplay_send_local(app->np, target, player_pad(app, &keys_single, 0));
        u8 p0, p1;
        if (!netplay_inputs(app->np, app->net_frame, &p0, &p1))
            return 0;
        tetris_pair_run_frame(p0, p1);
        app->net_frame++;
        if (app->net_frame % 120 == 0)
            netplay_send_checksum(app->np, app->net_frame, tetris_pair_checksum());
        tetris_pair_select(app->local);
        break;
    }
    }
    scores_track(app, 0);
    queue_audio(app);
    return 1;
}

static void update_title(App *app)
{
    char t[256], detail[200] = "";
    if (tetris_halted_reason())
        snprintf(detail, sizeof detail, tr(T_TITLE_UNPORTED_FMT), tetris_halted_reason());
    else if (app->np && app->net_started && netplay_desynced(app->np))
        snprintf(detail, sizeof detail, "%s", tr(T_TITLE_DESYNC));
    else if (app->np && app->net_started)
        snprintf(detail, sizeof detail, tr(T_TITLE_NET_FMT),
                 app->local == 0 ? "Mario" : "Luigi", netplay_delay(app->np));
    else if (app->paused)
        snprintf(detail, sizeof detail, "%s", tr(T_TITLE_PAUSED));
    else if (app->mode == MODE_LOCAL2P)
        snprintf(detail, sizeof detail, "%s", tr(T_TITLE_TWO_PLAYERS));
    if (detail[0])
        snprintf(t, sizeof t, "%s - %s", APP_NAME, detail);
    else
        snprintf(t, sizeof t, "%s", APP_NAME);
    if (strcmp(t, app->title) != 0) {
        snprintf(app->title, sizeof app->title, "%s", t);
        SDL_SetWindowTitle(app->win, app->title);
    }
}

static void render(App *app)
{
    int w, h;
    SDL_GetRendererOutputSize(app->ren, &w, &h);
    int ui = ui_scale(w);
    int bar = bar_visible(app) ? menubar_height(ui) : 0;
    if (app->fullscreen) bar = 0;      /* en pantalla completa la barra va encima */

    /* Mientras se espera al otro jugador sigue a la vista la pantalla anterior */
    Mode view = (app->mode == MODE_NET && !app->net_started) ? MODE_SINGLE : app->mode;
    int gw = game_width(view);
    if (app->tex_width != gw) {
        if (app->tex) SDL_DestroyTexture(app->tex);
        app->tex = SDL_CreateTexture(app->ren, SDL_PIXELFORMAT_ARGB8888,
                                     SDL_TEXTUREACCESS_STREAMING, gw, SCREEN_H);
        app->tex_width = gw;
    }

    void *pixels;
    int pitch;
    if (SDL_LockTexture(app->tex, NULL, &pixels, &pitch) == 0) {
        static Uint32 rgb[(2 * SCREEN_W + GAP) * SCREEN_H];
        compose(rgb, gw, view, app->local, &palettes[app->cfg.palette]);
        for (int y = 0; y < SCREEN_H; y++)
            memcpy((Uint8 *)pixels + y * pitch, &rgb[y * gw], (size_t)gw * 4);
        SDL_UnlockTexture(app->tex);
    }

    /* Escala entera más grande que cabe, centrada bajo la barra */
    int avail_h = h - bar;
    int s = w / gw < avail_h / SCREEN_H ? w / gw : avail_h / SCREEN_H;
    if (s < 1) s = 1;
    SDL_Rect dst = { (w - gw * s) / 2, bar + (avail_h - SCREEN_H * s) / 2, gw * s, SCREEN_H * s };

    SDL_SetRenderDrawColor(app->ren, 0, 0, 0, 255);
    SDL_RenderClear(app->ren);
    SDL_RenderCopy(app->ren, app->tex, NULL, &dst);
    if (bar_visible(app))
        menubar_draw(&app->bar, app->ren, w, ui);
    dialog_draw(&app->dlg, app->ren, w, h, ui);

    /* Para pruebas: captura de la ventana completa (--ui-shot) */
    if (ui_shot_path) {
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        if (s && SDL_RenderReadPixels(app->ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0)
            SDL_SaveBMP(s, ui_shot_path);
        SDL_FreeSurface(s);
        ui_shot_path = NULL;
    }
    SDL_RenderPresent(app->ren);
}

/* ---------------------------------------------------------------------- */
/* Arranque                                                                */
/* ---------------------------------------------------------------------- */

/* Muestra un error en la consola y en un cuadro de mensaje */
static int fatal(const char *text)
{
    fprintf(stderr, "%s\n", text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME, text, NULL);
    return 1;
}

/*
 * Prepara los datos del juego: si no hay assets (o se pidió --extract), los
 * extrae de la ROM; luego los carga. `extracted` dice si se acaban de extraer.
 */
static const u8 *prepare_game_data(const char *rom_path, const char *base,
                                   const char *assets_dir, int force_extract, int *extracted,
                                   char *error, size_t error_size)
{
    *extracted = 0;
    if (force_extract || !assets_present(assets_dir)) {
        char fallback[1024];
        const u8 *rom = NULL;
        if (rom_path) {
            rom = rom_load_quiet(rom_path);
        } else {
            rom = rom_load_quiet("tetris.gb");
            if (!rom) {
                snprintf(fallback, sizeof fallback, "%stetris.gb", base);
                rom = rom_load_quiet(fallback);
            }
        }
        if (!rom) {
            snprintf(error, error_size, tr(T_NEED_ROM_FMT), rom_error());
            return NULL;
        }
        if (assets_extract(rom, assets_dir) != 0) {
            snprintf(error, error_size, tr(T_EXTRACT_FAILED_FMT), assets_error());
            return NULL;
        }
        *extracted = 1;
    }

    const u8 *covered;
    const u8 *image = assets_load(assets_dir, &covered);
    if (!image) {
        snprintf(error, error_size, tr(T_LOAD_FAILED_FMT), assets_error(), EXE_NAME);
        return NULL;
    }
    tetris_set_rom_coverage(covered);
    return image;
}

/* En Windows el juego es una aplicación de ventana; si se lanzó desde una
 * terminal, los mensajes de texto van a esa terminal */
static void attach_console(void)
{
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if ((out == NULL || out == INVALID_HANDLE_VALUE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
    SetConsoleOutputCP(CP_UTF8);
#endif
}

int main(int argc, char **argv)
{
    attach_console();

    const char *rom_path = NULL;
    const char *assets_arg = NULL;
    int force_extract = 0;
    Mode mode = MODE_SINGLE;
    Headless h = { -1, NULL, NULL, { { 0, 0, 0, 0 } }, 0, 0, 0, 0 };
    int host_port = 0;
    const char *join_host = NULL;
    int join_port = NETPLAY_DEFAULT_PORT;
    int delay_arg = 0;
    const char *shot_file = NULL;   /* pruebas de la interfaz */
    const char *make_icon = NULL;   /* --make-icon: escribir el .ico y salir */
    int shot_menu = -1, shot_action = 0, shot_frames = 700;

    /* Rutas junto al ejecutable y preferencias (con el idioma) antes que nada */
    char base[1024] = "";
    char *sdl_base = SDL_GetBasePath();
    if (sdl_base) {
        snprintf(base, sizeof base, "%s", sdl_base);
        SDL_free(sdl_base);
    }
    App *app = calloc(1, sizeof *app);
    snprintf(app->settings_path, sizeof app->settings_path, "%ssettings.ini", base);
    settings_load(&app->cfg, app->settings_path);
    Language lang = i18n_from_code(app->cfg.language);
    i18n_set(lang < LANG_COUNT ? lang : detect_language());
    build_menus();

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        int more = i + 1 < argc;
        if (!strcmp(a, "--frames") && more) {
            h.frames = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(a, "--dump") && more) {
            h.dump = argv[++i];
        } else if (!strcmp(a, "--wav") && more) {
            h.wav = argv[++i];
        } else if (!strcmp(a, "--hold") && more && h.nkeys < 512) {
            KeyEvent *k = &h.keys[h.nkeys];
            k->player = 0;
            if (sscanf(argv[++i], "%ld:%ld:%x", &k->frame, &k->until, &k->mask) == 3)
                h.nkeys++;
        } else if ((!strcmp(a, "--key") || !strcmp(a, "--key2")) && more && h.nkeys < 512) {
            KeyEvent *k = &h.keys[h.nkeys];
            k->player = !strcmp(a, "--key2");
            if (sscanf(argv[++i], "%ld:%x", &k->frame, &k->mask) == 2) {
                k->until = k->frame;
                h.nkeys++;
            }
        } else if (!strcmp(a, "--random") && more) {
            h.seed = (Uint32)strtoul(argv[++i], NULL, 10);
            if (!h.seed) h.seed = 1;
        } else if (!strcmp(a, "--from") && more) {
            h.random_from = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(a, "--trace")) {
            h.trace = 1;
        } else if (!strcmp(a, "--local2p")) {
            mode = MODE_LOCAL2P;
        } else if (!strcmp(a, "--host")) {
            mode = MODE_NET;
            host_port = NETPLAY_DEFAULT_PORT;
            if (more && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9')
                host_port = atoi(argv[++i]);
        } else if (!strcmp(a, "--join") && more) {
            mode = MODE_NET;
            static char host[256];
            snprintf(host, sizeof host, "%s", argv[++i]);
            char *colon = strrchr(host, ':');
            if (colon) {
                *colon = 0;
                join_port = atoi(colon + 1);
            }
            join_host = host;
        } else if (!strcmp(a, "--delay") && more) {
            delay_arg = atoi(argv[++i]);
            if (delay_arg < 1 || delay_arg > 30) return fatal(tr(T_BAD_DELAY));
        } else if (!strcmp(a, "--assets") && more) {
            assets_arg = argv[++i];
        } else if (!strcmp(a, "--make-icon") && more) {
            make_icon = argv[++i];
        } else if (!strcmp(a, "--extract")) {
            force_extract = 1;
        } else if (!strcmp(a, "--ui-shot") && more) {
            shot_file = argv[++i];
        } else if (!strcmp(a, "--ui-menu") && more) {
            shot_menu = atoi(argv[++i]);
        } else if (!strcmp(a, "--ui-frames") && more) {
            shot_frames = atoi(argv[++i]);
        } else if (!strcmp(a, "--ui-action") && more) {
            shot_action = atoi(argv[++i]);
        } else if (a[0] == '-') {
            char text[256];
            snprintf(text, sizeof text, tr(T_UNKNOWN_OPTION_FMT), a);
            return fatal(text);
        } else {
            rom_path = a;
        }
    }

    snprintf(app->assets_dir, sizeof app->assets_dir, "%s", assets_arg ? assets_arg : "");
    if (!assets_arg) snprintf(app->assets_dir, sizeof app->assets_dir, "%sassets", base);
    snprintf(app->scores_path, sizeof app->scores_path, "%sscores.dat", base);
    scores_load(app);
    if (delay_arg) app->cfg.delay = delay_arg;
    if (host_port) app->cfg.port = host_port;

    char error[1024];
    int extracted;
    app->rom = prepare_game_data(rom_path, base, app->assets_dir, force_extract, &extracted,
                                 error, sizeof error);
    if (!app->rom) return fatal(error);
    if (extracted)
        printf(tr(T_EXTRACTED_CONSOLE_FMT), app->assets_dir), printf("\n");

    /* Red por línea de comandos: conectar antes de abrir la ventana */
    if (mode == MODE_NET) {
        app->np = join_host
            ? netplay_join(join_host, join_port, assets_checksum())
            : netplay_host(app->cfg.port, app->cfg.delay, assets_checksum());
        if (!app->np) {
            snprintf(error, sizeof error, "Red: %s", netplay_error());
            return fatal(error);
        }
    }

    if (h.frames >= 0) {
        if (mode == MODE_SINGLE) tetris_power_on(app->rom);
        else tetris_pair_power_on(app->rom);
        if (app->np) {
            fprintf(stderr, "%s\n", netplay_message(app->np));
            while (netplay_poll(app->np) == NETPLAY_WAITING)
                SDL_Delay(5);
            if (netplay_poll(app->np) != NETPLAY_READY) {
                fprintf(stderr, "Red: %s\n", netplay_message(app->np));
                return 1;
            }
        }
        int r = run_headless(&h, mode, app->np);
        netplay_close(app->np);
        return r;
    }

    /* Ícono: la cúpula del título, sacada de los datos del juego */
    static u32 icon[ICON_SIZE * ICON_SIZE];
    icon_render(app->rom, icon);
    if (make_icon) {
        if (icon_write_ico(make_icon, icon) != 0) {
            snprintf(error, sizeof error, tr(T_AS_WRITE_FMT), make_icon);
            return fatal(error);
        }
        printf("%s\n", make_icon);
        return 0;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        snprintf(error, sizeof error, "SDL_Init: %s", SDL_GetError());
        return fatal(error);
    }

    /* Audio: si no hay dispositivo, el juego sigue en silencio */
    SDL_AudioSpec want = { 0 }, have;
    want.freq = APU_SAMPLE_RATE;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 512;
    app->audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (app->audio) SDL_PauseAudioDevice(app->audio, 0);

    app->mode = mode == MODE_NET ? MODE_NET : mode;
    app->win = SDL_CreateWindow(APP_NAME, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                game_width(mode) * app->cfg.scale, SCREEN_H * app->cfg.scale,
                                SDL_WINDOW_RESIZABLE | (shot_file ? SDL_WINDOW_HIDDEN : 0));
    app->ren = SDL_CreateRenderer(app->win, -1, shot_file ? SDL_RENDERER_SOFTWARE
                                  : SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app->win || !app->ren) {
        snprintf(error, sizeof error, "SDL: %s", SDL_GetError());
        return fatal(error);
    }
    SDL_SetWindowMinimumSize(app->win, SCREEN_W, SCREEN_H + menubar_height(1));
    {
        static u32 big[96 * 96];
        icon_scale(icon, ICON_SIZE, big, 96);
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(big, 96, 96, 32, 96 * 4,
                                                            SDL_PIXELFORMAT_ARGB8888);
        if (s) {
            SDL_SetWindowIcon(app->win, s);
            SDL_FreeSurface(s);
        }
    }

    app->bar = (MenuBar){ menus, COUNT(menus), menu_state, app, -1, -1, 0 };
    app->running = 1;
    if (mode == MODE_NET) {
        app->mode = MODE_NET;
        dialog_open(&app->dlg, DIALOG_WAIT, TAG_NET_WAIT, tr(T_NET_TITLE), netplay_message(app->np));
    } else {
        set_mode(app, mode);
    }
    resize_window(app);
    if (extracted) {
        char text[1200];
        snprintf(text, sizeof text, tr(T_EXTRACTED_TEXT_FMT), app->assets_dir);
        message(app, tr(T_ASSETS_TITLE), text);
    }

    /* Prueba de la interfaz: 700 cuadros de juego, un menú o diálogo y una
     * captura, sin mostrar la ventana */
    if (shot_file) {
        app->dlg.kind = DIALOG_NONE;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {}
        /* Con --key, botones programados (solo un jugador); si no, el teclado */
        RandomPad rnd[2] = { { 0, 0, 0 }, { 0, 0, 0 } };
        for (int f = 0; f < shot_frames; f++) {
            if (h.nkeys && app->mode == MODE_SINGLE) {
                tetris_run_frame(headless_pad(&h, rnd, 0, f));
                scores_track(app, 0);
            } else {
                step(app);
            }
        }
        if (shot_menu >= 0) {
            app->bar.open = shot_menu;
            app->bar.hover = 1;
        }
        if (shot_action) do_action(app, shot_action);
        ui_shot_path = shot_file;
        render(app);
        SDL_DestroyRenderer(app->ren);
        SDL_DestroyWindow(app->win);
        SDL_Quit();
        return 0;
    }

    const double freq = (double)SDL_GetPerformanceFrequency();
    const double frame_time = 1.0 / FRAME_RATE;
    app->last = SDL_GetPerformanceCounter();

    while (app->running) {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            handle_event(app, &e);

        update_net(app);

        Uint64 now = SDL_GetPerformanceCounter();
        app->acc += (double)(now - app->last) / freq;
        app->last = now;
        if (app->acc > frame_time * 5) app->acc = frame_time * 5;   /* tras una pausa larga */

        if (!game_running(app)) {
            app->acc = 0;
        } else {
            while (app->acc >= frame_time) {
                if (!step(app)) {
                    app->acc = frame_time;  /* falta el botón del otro: esperamos */
                    break;
                }
                app->acc -= frame_time;
            }
        }

        update_title(app);
        render(app);
    }

    scores_track(app, 1);
    settings_save(&app->cfg, app->settings_path);
    netplay_close(app->np);
    if (app->audio) SDL_CloseAudioDevice(app->audio);
    for (int i = 0; i < 2; i++)
        if (app->pads[i]) SDL_GameControllerClose(app->pads[i]);
    if (app->tex) SDL_DestroyTexture(app->tex);
    SDL_DestroyRenderer(app->ren);
    SDL_DestroyWindow(app->win);
    SDL_Quit();
    return 0;
}
