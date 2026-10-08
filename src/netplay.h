/*
 * Juego en red en lockstep: las dos computadoras simulan el par de consolas
 * completo y solo se mandan los botones de cada cuadro. Cada botón local se
 * aplica `delay` cuadros después de leerse, para darle tiempo de llegar al
 * otro lado; un cuadro se simula solo cuando ya se conocen los dos.
 */
#ifndef NETPLAY_H
#define NETPLAY_H

#include "gb.h"

#define NETPLAY_DEFAULT_PORT  5005
#define NETPLAY_DEFAULT_DELAY 4

typedef enum {
    NETPLAY_WAITING,    /* esperando conexión o saludo */
    NETPLAY_READY,      /* jugando */
    NETPLAY_CLOSED,     /* el otro se fue o hubo un error */
} NetplayStatus;

typedef struct Netplay Netplay;

/* El anfitrión es el jugador 1 y decide el retraso. `content` es la suma de
 * los datos del juego (assets_checksum): si no coincide, no se juega. */
Netplay *netplay_host(int port, int delay, u32 content);
Netplay *netplay_join(const char *host, int port, u32 content);

/* Atiende la red. Llamar seguido, haya o no cuadros que simular. */
NetplayStatus netplay_poll(Netplay *np);

int  netplay_local_player(const Netplay *np);   /* 0 = Mario, 1 = Luigi */
int  netplay_delay(const Netplay *np);

/* ¿Ya se leyó y envió el botón local para ese cuadro? */
int  netplay_has_local(const Netplay *np, u32 frame);
void netplay_send_local(Netplay *np, u32 frame, u8 pad);

/* 1 si se conocen los botones de ambos para ese cuadro */
int  netplay_inputs(const Netplay *np, u32 frame, u8 *pad0, u8 *pad1);

/* Detección de desincronización: cada lado manda una suma del estado */
void netplay_send_checksum(Netplay *np, u32 frame, u32 sum);
int  netplay_desynced(const Netplay *np);

const char *netplay_message(const Netplay *np);

/* Por qué falló netplay_host o netplay_join */
const char *netplay_error(void);
void netplay_close(Netplay *np);

#endif
