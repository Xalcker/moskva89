#include "link.h"

GB *link_peer;
int link_immediate;
unsigned link_events;

#define SB(g) (g)->io[rSB - 0xFF00]
#define SC(g) (g)->io[rSC - 0xFF00]
#define IF(g) (g)->io[rIF - 0xFF00]

static int armed(const GB *g)
{
    return (SC(g) & 0x81) == 0x80;
}

static void finish(GB *g)
{
    SC(g) &= 0x7F;
    IF(g) |= IEF_SERIAL;
}

/* Los dos registros de desplazamiento intercambian su contenido */
static void exchange(GB *master, GB *slave)
{
    u8 sent = SB(master);
    SB(master) = SB(slave);
    SB(slave) = sent;
    finish(master);
    finish(slave);
    master->serial_master_pending = 0;
    link_events++;
}

/* Nadie respondió: entran unos, como con el cable desconectado */
static void finish_alone(GB *g)
{
    SB(g) = 0xFF;
    finish(g);
    g->serial_master_pending = 0;
    link_events++;
}

void link_sc_written(void)
{
    u8 sc = SC(&gb);

    if ((sc & 0x81) == 0x81) {          /* Transferencia con reloj interno */
        if (link_peer && armed(link_peer))
            exchange(&gb, link_peer);
        else if (!link_peer || link_immediate)
            finish_alone(&gb);
        else
            gb.serial_master_pending = 1;
    } else if ((sc & 0x81) == 0x80) {   /* Armada, esperando el reloj del otro */
        if (link_peer && link_peer->serial_master_pending)
            exchange(link_peer, &gb);
    }
}

void link_timeout(GB *master)
{
    if (master->serial_master_pending)
        finish_alone(master);
}
