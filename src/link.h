/*
 * Cable link entre dos consolas del mismo proceso.
 *
 * Modelo: la consola con reloj interno (SC = $81, el "maestro") intercambia
 * su SB con el de la otra en cuanto esta queda armada con reloj externo
 * (SC = $80). Ambas reciben la interrupción serial, que se atiende en el
 * siguiente punto de revisión de interrupciones de cada una.
 *
 * - Si no hay otra consola, la transferencia termina sola y se reciben $FF,
 *   igual que con el cable desconectado.
 * - Si la otra consola no está armada, la transferencia queda pendiente hasta
 *   que se arme, o hasta que termine un cuadro sin armarse (entonces $FF).
 */
#ifndef LINK_H
#define LINK_H

#include "gb.h"

/* La otra consola (su estado guardado mientras no es la actual), o NULL */
extern GB *link_peer;

/* Si vale 1, una transferencia que no encuentra a la otra consola armada se
 * resuelve de inmediato con $FF en lugar de quedar pendiente. */
extern int link_immediate;

/* Cuenta los intercambios; el planificador lo usa para detectar progreso */
extern unsigned link_events;

/* gb.c lo llama al escribir SC */
void link_sc_written(void);

/* La otra consola terminó un cuadro sin armarse: la transferencia pendiente
 * de `master` termina con $FF. */
void link_timeout(GB *master);

#endif
