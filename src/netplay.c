#include "netplay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "i18n.h"
#include "net.h"

#define PROTOCOL_VERSION 2
#define RING 512                    /* cuadros de botones que se recuerdan */
#define CHECKS 64

/* Todos los mensajes miden 12 bytes */
enum { MSG_HELLO = 'H', MSG_INPUT = 'I', MSG_CHECKSUM = 'C' };

typedef struct {
    u8 type, pad, unused[2];
    u32 frame, value;
} Message;

struct Netplay {
    Net *net;
    int hosting, connected, greeted;
    int local, delay;
    u32 content;                    /* suma de los datos del juego */
    NetplayStatus status;
    char message[160];

    u8 pads[2][RING];
    u32 known_frame[2][RING];       /* qué cuadro guarda cada casilla */
    u8 known[2][RING];

    u8 rx[12];
    int rx_len;

    struct { u32 frame, sum; int mine, theirs; u32 my_sum, their_sum; } checks[CHECKS];
    int desynced;
};

static void put32(u8 *p, u32 v) { for (int i = 0; i < 4; i++) p[i] = (u8)(v >> (8 * i)); }
static u32 get32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

static void send_msg(Netplay *np, u8 type, u8 pad, u32 frame, u32 value)
{
    u8 b[12] = { type, pad, 0, 0 };
    put32(b + 4, frame);
    put32(b + 8, value);
    if (np->status != NETPLAY_CLOSED && net_send(np->net, b, sizeof b) != 0) {
        np->status = NETPLAY_CLOSED;
        snprintf(np->message, sizeof np->message, "%s", tr(T_NP_LOST));
    }
}

static void store_input(Netplay *np, int player, u32 frame, u8 pad)
{
    int slot = (int)(frame % RING);
    np->pads[player][slot] = pad;
    np->known_frame[player][slot] = frame;
    np->known[player][slot] = 1;
}

static Netplay *create(int hosting, int delay, u32 content)
{
    Netplay *np = calloc(1, sizeof *np);
    np->hosting = hosting;
    np->local = hosting ? 0 : 1;
    np->delay = delay;
    np->content = content;
    np->status = NETPLAY_WAITING;
    return np;
}

/* Los primeros `delay` cuadros no tienen botones de nadie */
static void prefill(Netplay *np)
{
    for (u32 f = 0; f < (u32)np->delay; f++)
        for (int p = 0; p < 2; p++)
            store_input(np, p, f, 0);
}

Netplay *netplay_host(int port, int delay, u32 content)
{
    Net *n = net_listen(port);
    if (!n) return NULL;
    Netplay *np = create(1, delay, content);
    np->net = n;
    snprintf(np->message, sizeof np->message, tr(T_NP_HOST_WAIT_FMT), port);
    return np;
}

Netplay *netplay_join(const char *host, int port, u32 content)
{
    Net *n = net_connect(host, port, 5000);
    if (!n) return NULL;
    Netplay *np = create(0, 0, content);
    np->net = n;
    np->connected = 1;
    send_msg(np, MSG_HELLO, 0, PROTOCOL_VERSION, content);
    snprintf(np->message, sizeof np->message, "%s", tr(T_NP_JOIN_WAIT));
    return np;
}

static void handle(Netplay *np, const u8 *b)
{
    Message m = { b[0], b[1], { 0, 0 }, get32(b + 4), get32(b + 8) };
    int remote = 1 - np->local;

    switch (m.type) {
    case MSG_HELLO:
        /* Saludo: versión del protocolo, retraso (lo pone el anfitrión) y la
         * suma de los datos del juego de cada lado */
        if (m.frame != PROTOCOL_VERSION) {
            np->status = NETPLAY_CLOSED;
            snprintf(np->message, sizeof np->message,
                     "%s", tr(T_NP_VERSION));
            return;
        }
        if (np->hosting)
            send_msg(np, MSG_HELLO, (u8)np->delay, PROTOCOL_VERSION, np->content);
        else
            np->delay = m.pad;
        if (m.value != np->content) {
            np->status = NETPLAY_CLOSED;
            snprintf(np->message, sizeof np->message,
                     "%s", tr(T_NP_CONTENT));
            return;
        }
        prefill(np);
        np->greeted = 1;
        np->status = NETPLAY_READY;
        snprintf(np->message, sizeof np->message, "%s", tr(T_NP_CONNECTED));
        break;
    case MSG_INPUT:
        store_input(np, remote, m.frame, m.pad);
        break;
    case MSG_CHECKSUM: {
        int i = (int)(m.frame / 120 % CHECKS);
        if (np->checks[i].frame != m.frame) {
            np->checks[i].frame = m.frame;
            np->checks[i].mine = 0;
        }
        np->checks[i].theirs = 1;
        np->checks[i].their_sum = m.value;
        if (np->checks[i].mine && np->checks[i].my_sum != m.value)
            np->desynced = 1;
        break;
    }
    default:
        break;
    }
}

NetplayStatus netplay_poll(Netplay *np)
{
    if (np->status == NETPLAY_CLOSED) return np->status;

    if (!np->connected) {
        int r = net_accept(np->net);
        if (r < 0) {
            np->status = NETPLAY_CLOSED;
            snprintf(np->message, sizeof np->message, "%s", tr(T_NP_ACCEPT_ERROR));
            return np->status;
        }
        if (r == 0) return np->status;
        np->connected = 1;
        snprintf(np->message, sizeof np->message, "%s", tr(T_NP_PEER_CONNECTED));
    }

    for (;;) {
        int r = net_recv(np->net, np->rx + np->rx_len, sizeof np->rx - (size_t)np->rx_len);
        if (r < 0) {
            np->status = NETPLAY_CLOSED;
            snprintf(np->message, sizeof np->message, "%s", tr(T_NP_PEER_LEFT));
            break;
        }
        if (r == 0) break;
        np->rx_len += r;
        if (np->rx_len == (int)sizeof np->rx) {
            handle(np, np->rx);
            np->rx_len = 0;
        }
    }
    return np->status;
}

int netplay_local_player(const Netplay *np) { return np->local; }
int netplay_delay(const Netplay *np) { return np->delay; }

static int has(const Netplay *np, int player, u32 frame)
{
    int slot = (int)(frame % RING);
    return np->known[player][slot] && np->known_frame[player][slot] == frame;
}

int netplay_has_local(const Netplay *np, u32 frame)
{
    return has(np, np->local, frame);
}

void netplay_send_local(Netplay *np, u32 frame, u8 pad)
{
    store_input(np, np->local, frame, pad);
    send_msg(np, MSG_INPUT, pad, frame, 0);
}

int netplay_inputs(const Netplay *np, u32 frame, u8 *pad0, u8 *pad1)
{
    if (!has(np, 0, frame) || !has(np, 1, frame)) return 0;
    int slot = (int)(frame % RING);
    *pad0 = np->pads[0][slot];
    *pad1 = np->pads[1][slot];
    return 1;
}

void netplay_send_checksum(Netplay *np, u32 frame, u32 sum)
{
    int i = (int)(frame / 120 % CHECKS);
    if (np->checks[i].frame != frame) {
        np->checks[i].frame = frame;
        np->checks[i].theirs = 0;
    }
    np->checks[i].mine = 1;
    np->checks[i].my_sum = sum;
    if (np->checks[i].theirs && np->checks[i].their_sum != sum)
        np->desynced = 1;
    send_msg(np, MSG_CHECKSUM, 0, frame, sum);
}

int netplay_desynced(const Netplay *np)
{
    return np->desynced;
}

const char *netplay_message(const Netplay *np)
{
    return np->message;
}

void netplay_close(Netplay *np)
{
    if (!np) return;
    net_close(np->net);
    free(np);
}

const char *netplay_error(void)
{
    return net_error();
}
