/* Con -std=c99, getaddrinfo y gethostname (POSIX) quedan ocultos sin esto. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200112L
#endif

#include "net.h"

#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define BAD_SOCKET INVALID_SOCKET
#define close_socket closesocket
static int would_block(void) { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define BAD_SOCKET (-1)
#define close_socket close
static int would_block(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }
#endif

struct Net {
    sock_t listener;
    sock_t peer;
};

static char error_text[160];

const char *net_error(void)
{
    return error_text;
}

static int startup(void)
{
#ifdef _WIN32
    static int done;
    if (!done) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            snprintf(error_text, sizeof error_text, "%s", tr(T_NET_WINSOCK));
            return 0;
        }
        done = 1;
    }
#endif
    return 1;
}

static void set_nonblocking(sock_t s)
{
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
}

/* Sin el algoritmo de Nagle: cada cuadro manda un mensaje pequeño */
static void set_nodelay(sock_t s)
{
    int on = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on);
}

Net *net_listen(int port)
{
    if (!startup()) return NULL;
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == BAD_SOCKET) {
        snprintf(error_text, sizeof error_text, "%s", tr(T_NET_SOCKET));
        return NULL;
    }
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof on);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);
    if (bind(s, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(s, 1) != 0) {
        snprintf(error_text, sizeof error_text, tr(T_NET_LISTEN_FMT), port);
        close_socket(s);
        return NULL;
    }
    set_nonblocking(s);

    Net *n = calloc(1, sizeof *n);
    n->listener = s;
    n->peer = BAD_SOCKET;
    return n;
}

int net_accept(Net *n)
{
    if (n->peer != BAD_SOCKET) return 1;
    sock_t c = accept(n->listener, NULL, NULL);
    if (c == BAD_SOCKET)
        return would_block() ? 0 : -1;
    set_nonblocking(c);
    set_nodelay(c);
    n->peer = c;
    close_socket(n->listener);
    n->listener = BAD_SOCKET;
    return 1;
}

Net *net_connect(const char *host, int port, int timeout_ms)
{
    if (!startup()) return NULL;

    char port_text[16];
    snprintf(port_text, sizeof port_text, "%d", port);
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port_text, &hints, &res) != 0 || !res) {
        snprintf(error_text, sizeof error_text, tr(T_NET_HOST_FMT), host);
        return NULL;
    }

    sock_t s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == BAD_SOCKET) {
        freeaddrinfo(res);
        snprintf(error_text, sizeof error_text, "%s", tr(T_NET_SOCKET));
        return NULL;
    }
    set_nonblocking(s);
    int r = connect(s, res->ai_addr, (int)res->ai_addrlen);
    freeaddrinfo(res);

    if (r != 0 && !would_block()) {
        snprintf(error_text, sizeof error_text, tr(T_NET_CONNECT_FMT), host, port);
        close_socket(s);
        return NULL;
    }
    if (r != 0) {
        fd_set wr, ex;
        FD_ZERO(&wr);
        FD_ZERO(&ex);
        FD_SET(s, &wr);
        FD_SET(s, &ex);
        struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
        int ready = select((int)s + 1, NULL, &wr, &ex, &tv);
        int err = 0;
        socklen_t len = sizeof err;
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &len);
        if (ready <= 0 || FD_ISSET(s, &ex) || err != 0) {
            snprintf(error_text, sizeof error_text, tr(T_NET_CONNECT_FMT), host, port);
            close_socket(s);
            return NULL;
        }
    }
    set_nodelay(s);

    Net *n = calloc(1, sizeof *n);
    n->listener = BAD_SOCKET;
    n->peer = s;
    return n;
}

int net_send(Net *n, const void *data, size_t len)
{
    const char *p = data;
    while (len) {
        int r = (int)send(n->peer, p, (int)len, 0);
        if (r < 0) {
            if (would_block()) continue;    /* Búfer lleno: los mensajes son pequeños */
            return -1;
        }
        p += r;
        len -= (size_t)r;
    }
    return 0;
}

int net_recv(Net *n, void *buf, size_t len)
{
    int r = (int)recv(n->peer, buf, (int)len, 0);
    if (r > 0) return r;
    if (r == 0) return -1;              /* El otro cerró */
    return would_block() ? 0 : -1;
}

void net_close(Net *n)
{
    if (!n) return;
    if (n->peer != BAD_SOCKET) close_socket(n->peer);
    if (n->listener != BAD_SOCKET) close_socket(n->listener);
    free(n);
}

int net_local_addresses(char *out, size_t size)
{
    out[0] = 0;
    if (!startup()) return 0;
    char name[256];
    if (gethostname(name, sizeof name) != 0) return 0;

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(name, NULL, &hints, &res) != 0) return 0;

    int count = 0;
    for (struct addrinfo *p = res; p; p = p->ai_next) {
        const unsigned char *ip =
            (const unsigned char *)&((struct sockaddr_in *)p->ai_addr)->sin_addr;
        char text[32];
        snprintf(text, sizeof text, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        if (ip[0] == 127 || strstr(out, text)) continue;
        if (strlen(out) + strlen(text) + 3 >= size) break;
        if (count++) strcat(out, ", ");
        strcat(out, text);
    }
    freeaddrinfo(res);
    return count;
}
