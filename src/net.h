/*
 * Conexión TCP mínima y portable (Winsock en Windows, sockets BSD en el
 * resto) para el juego en red. Todo es no bloqueante salvo connect.
 */
#ifndef NET_H
#define NET_H

#include <stddef.h>

typedef struct Net Net;

/* Escucha en `port` y devuelve un servidor; NULL si falla */
Net *net_listen(int port);

/* Intenta aceptar a un cliente. 1 = conectado, 0 = todavía no, -1 = error */
int net_accept(Net *n);

/* Se conecta a host:port (espera hasta `timeout_ms`); NULL si falla */
Net *net_connect(const char *host, int port, int timeout_ms);

/* Envía todo el búfer; -1 si se cortó la conexión */
int net_send(Net *n, const void *data, size_t len);

/* Recibe lo que haya, sin bloquear: bytes leídos, 0 si no hay nada, -1 si
 * se cortó la conexión */
int net_recv(Net *n, void *buf, size_t len);

void net_close(Net *n);

/* Direcciones IPv4 de esta computadora, separadas por comas (sin 127.x).
 * Devuelve cuántas encontró. */
int net_local_addresses(char *out, size_t size);

/* Mensaje del último error, para mostrarlo al usuario */
const char *net_error(void);

#endif
