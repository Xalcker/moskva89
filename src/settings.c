#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void settings_defaults(Settings *s)
{
    memset(s, 0, sizeof *s);
    s->palette = 0;
    s->scale = 4;
    s->sound = 1;
    s->save_scores = 1;
    s->volume = 100;
    s->delay = 4;
    s->port = 5005;
    snprintf(s->last_join, sizeof s->last_join, "127.0.0.1");
}

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void settings_load(Settings *s, const char *path)
{
    settings_defaults(s);
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[256];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        const char *key = line, *value = eq + 1;
        if (!strcmp(key, "palette"))        s->palette = clamp(atoi(value), 0, 2);
        else if (!strcmp(key, "scale"))     s->scale = clamp(atoi(value), 1, 6);
        else if (!strcmp(key, "sound"))     s->sound = atoi(value) != 0;
        else if (!strcmp(key, "save_scores")) s->save_scores = atoi(value) != 0;
        else if (!strcmp(key, "volume"))    s->volume = clamp(atoi(value), 25, 100);
        else if (!strcmp(key, "delay"))     s->delay = clamp(atoi(value), 1, 30);
        else if (!strcmp(key, "port"))      s->port = clamp(atoi(value), 1, 65535);
        else if (!strcmp(key, "last_join")) snprintf(s->last_join, sizeof s->last_join, "%s", value);
        else if (!strcmp(key, "language"))  snprintf(s->language, sizeof s->language, "%.2s", value);
    }
    fclose(f);
}

void settings_save(const Settings *s, const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "# Preferencias de Tetris; se reescribe al salir\n");
    fprintf(f, "palette=%d\nscale=%d\nsound=%d\nsave_scores=%d\nvolume=%d\ndelay=%d\nport=%d\n"
               "last_join=%s\nlanguage=%s\n",
            s->palette, s->scale, s->sound, s->save_scores, s->volume, s->delay, s->port,
            s->last_join, s->language);
    fclose(f);
}
