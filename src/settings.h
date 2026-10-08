/* Preferencias que se recuerdan entre corridas (settings.ini, clave=valor) */
#ifndef SETTINGS_H
#define SETTINGS_H

typedef struct {
    int palette;            /* 0 DMG, 1 Pocket, 2 grises */
    int scale;              /* tamaño de la ventana: 1-6 */
    int sound;              /* 0/1 */
    int save_scores;        /* 0/1: guardar los récords al apagar (mejora) */
    int volume;             /* 25, 50, 75 o 100 */
    int delay;              /* retraso de entrada en red, en cuadros */
    int port;               /* puerto para crear partida */
    char last_join[128];    /* última dirección a la que se unió */
    char language[8];       /* "es", "en"; vacío = el del sistema */
} Settings;

void settings_defaults(Settings *s);
void settings_load(Settings *s, const char *path);
void settings_save(const Settings *s, const char *path);

#endif
