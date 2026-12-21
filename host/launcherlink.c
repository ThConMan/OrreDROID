/* The launcher link (host/launcherlink.h has what it is): the connection, its queue out, and its messages in.
 * The socket is non-blocking and only touched from colo_launcher_frame and colo_launcher_send, both on the game's thread
 * (as host/online.c's is), so nothing here needs a lock. */
#ifdef _WIN32
#include <winsock2.h>   /* before anything brings in windows.h */
#endif
#include "launcherlink.h"
#include "shadowtrade.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#include <sys/select.h>
#endif
#include <time.h>

enum { LINK_LINE_MAX = 1024, HANDLERS = 16 };   /* not LINE_MAX: macOS <limits.h> defines that */
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL   /* a launcher gone while the game sends: an error, not SIGPIPE ending the game */
#else
#define SEND_FLAGS 0
#endif
#define QUEUE_LIMIT (64u << 20)   /* a launcher that has stopped reading: the link closes rather than hold more */
#define DATA_LIMIT (1u << 20)     /* the most a message from the launcher can carry */

static int wanted = -1;           /* COLO_LINK set */
static int tried, up, sock = -1;
static char token[80];
static u16 port;
/* Linking again (COLO_LINK_FILE): the file the launcher keeps its link's port:token in. A launcher closed while the game
 * runs takes its end of the link with it; the game reads the file every few seconds and links to the launcher opened
 * next (or the same one, back), so a trade goes through the game and not round it. */
static const char* link_file;
static char file_seen[100];       /* the file's text the last try was made with */
static u64 next_look_ms, last_try_ms;
static int connecting;            /* a non-blocking connect under way on sock */
static u32 links;                 /* times linked: what a launcher sent is for that link only */
enum { LOOK_MS = 2000, RETRY_SAME_MS = 30000 };
static struct { char verb[24]; ColoLinkHandler fn; } handlers[HANDLERS];
static u8* out;                   /* queued, not sent: out[out_at..out_len) */
static u32 out_len, out_at, out_cap;
static char line[LINK_LINE_MAX];       /* the message coming in: its line, then its data */
static u32 line_len;
static u8* data;
static u32 data_size, data_got;
static int in_data;

int colo_launcher_wanted(void)
{
    if (wanted < 0) {
        const char* v = getenv("COLO_LINK");
        wanted = 0;
        if (v && *v) {
            const char* colon = strchr(v, ':');
            const long p = atol(v);
            if (colon && p > 0 && p < 65536 && strlen(colon + 1) < sizeof token) {
                port = (u16)p;
                snprintf(token, sizeof token, "%s", colon + 1);
                wanted = 1;
            } else colo_log("launcher link: COLO_LINK isn't port:token\n");
        }
        const char* f = getenv("COLO_LINK_FILE");
        if (wanted && f && *f) link_file = f;
    }
    return wanted;
}

int colo_launcher_linked(void) { return up; }
u32 colo_launcher_link_number(void) { return up ? links : 0; }

void colo_launcher_handle(const char* verb, ColoLinkHandler fn)
{
    for (int i = 0; i < HANDLERS; i++)
        if (!handlers[i].fn || !strcmp(handlers[i].verb, verb)) {
            snprintf(handlers[i].verb, sizeof handlers[i].verb, "%s", verb);
            handlers[i].fn = fn;
            return;
        }
    colo_log("launcher link: no room for a handler of %s\n", verb);
}

static void close_link(const char* why)
{
    if (sock >= 0) {
#ifdef _WIN32
        closesocket(sock);
#else
        close(sock);
#endif
    }
    if (up || (sock >= 0 && !connecting && why)) colo_log("launcher link: closed (%s)\n", why);
    sock = -1;
    up = 0;
    connecting = 0;
    out_len = out_at = 0;
    line_len = 0;
    in_data = 0;
    data_size = data_got = 0;
}

static int would_block(void)
{
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

/* as much of the queue as the connection takes now */
static void flush(void)
{
    while (up && out_at < out_len) {
        const int sent = (int)send(sock, (const char*)out + out_at, (int)(out_len - out_at > 0x40000 ? 0x40000 : out_len - out_at), SEND_FLAGS);
        if (sent <= 0) {
            if (sent < 0 && would_block()) return;
            close_link("the launcher went away");
            return;
        }
        out_at += (u32)sent;
    }
    if (out_at == out_len) out_at = out_len = 0;
}

static int queue(const void* p, u32 n)
{
    if (out_at && out_len + n > out_cap) {   /* what is sent goes from the front first */
        memmove(out, out + out_at, out_len - out_at);
        out_len -= out_at;
        out_at = 0;
    }
    if (out_len + n > out_cap) {
        u32 cap = out_cap ? out_cap : 0x10000;
        while (cap < out_len + n) cap *= 2;
        u8* grown = realloc(out, cap);
        if (!grown) { close_link("out of memory"); return 0; }
        out = grown;
        out_cap = cap;
    }
    memcpy(out + out_len, p, n);
    out_len += n;
    return 1;
}

int colo_launcher_send(const char* text, const void* payload, u32 size)
{
    if (!up) return 0;
    char head[LINK_LINE_MAX];
    const int n = size ? snprintf(head, sizeof head, "%s bytes=%u\n", text, size) : snprintf(head, sizeof head, "%s\n", text);
    if (n <= 0 || n >= (int)sizeof head) { colo_log("launcher link: a line too long: %.40s\n", text); return 0; }
    if (out_len - out_at + (u32)n + size > QUEUE_LIMIT) { close_link("the launcher isn't reading"); return 0; }
    if (!queue(head, (u32)n) || (size && !queue(payload, size))) return 0;
    flush();
    return up;
}

u32 colo_launcher_queued(void) { return up ? out_len - out_at : 0; }

int colo_launcher_word(const char* text, const char* key, char* outv, size_t n)
{
    const size_t k = strlen(key);
    for (const char* p = text; (p = strstr(p, key)) != NULL; p += k) {
        if ((p != text && p[-1] != ' ') || p[k] != '=') continue;
        const char* v = p + k + 1;
        size_t len = strcspn(v, " ");
        if (len >= n) len = n - 1;
        memcpy(outv, v, len);
        outv[len] = 0;
        return 1;
    }
    return 0;
}

static void dispatch(void)
{
    char verb[24];
    const size_t len = strcspn(line, " ");
    snprintf(verb, sizeof verb, "%.*s", (int)(len < sizeof verb ? len : sizeof verb - 1), line);
    if (!strcmp(verb, "welcome")) { colo_log("launcher link: %s\n", line); return; }
    for (int i = 0; i < HANDLERS && handlers[i].fn; i++)
        if (!strcmp(handlers[i].verb, verb)) { handlers[i].fn(line, data_size ? data : NULL, data_size); return; }
    static int said;
    if (said++ < 8) colo_log("launcher link: nothing takes \"%s\"\n", verb);
}

/* a whole line has come: dispatched now, or once its data has come */
static void line_done(void)
{
    line[line_len] = 0;
    while (line_len && line[line_len - 1] == '\r') line[--line_len] = 0;
    line_len = 0;
    if (!line[0]) return;
    char v[16];
    data_size = data_got = 0;
    if (colo_launcher_word(line, "bytes", v, sizeof v)) {
        const unsigned long n = strtoul(v, NULL, 10);
        if (n > DATA_LIMIT) { close_link("a message too big"); return; }
        if (n) {
            u8* grown = realloc(data, n);
            if (!grown) { close_link("out of memory"); return; }
            data = grown;
            data_size = (u32)n;
            in_data = 1;
            return;
        }
    }
    dispatch();
}

static void receive(void)
{
    u8 buf[0x4000];
    while (up) {
        const int got = (int)recv(sock, (char*)buf, sizeof buf, 0);
        if (got > 0 && getenv("COLO_LINK_LOG")) colo_log("launcher link: got %d bytes (line %u, data %u of %u)\n", got, line_len, data_got, data_size);
        if (got == 0) { close_link("the launcher closed it"); return; }
        if (got < 0) { if (!would_block()) close_link("the launcher went away"); return; }
        for (int i = 0; i < got && up;) {
            if (in_data) {
                u32 take = data_size - data_got;
                if (take > (u32)(got - i)) take = (u32)(got - i);
                memcpy(data + data_got, buf + i, take);
                data_got += take;
                i += (int)take;
                if (data_got == data_size) { in_data = 0; dispatch(); data_size = 0; }
                continue;
            }
            const u8 c = buf[i++];
            if (c == '\n') line_done();
            else if (line_len < LINK_LINE_MAX - 1) line[line_len++] = (char)c;
            else { close_link("a line too long"); return; }
        }
    }
}

static u64 now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000u + (u64)t.tv_nsec / 1000000u;
}

static int sockets_ready(void)
{
#ifdef _WIN32
    static int started;
    WSADATA wsa;
    if (!started && WSAStartup(MAKEWORD(2, 2), &wsa)) { colo_log("launcher link: no sockets\n"); return 0; }
    started = 1;
#endif
    return 1;
}

static void nonblocking(void)
{
    int on = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on);
#ifdef SO_NOSIGPIPE
    setsockopt(sock, SOL_SOCKET, SO_NOSIGPIPE, (const char*)&on, sizeof on);   /* (macOS: no MSG_NOSIGNAL) */
#endif
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(sock, FIONBIO, &nb);
#else
    ioctl(sock, FIONBIO, &on);
#endif
}

/* linked: hello, with the token the launcher listening now gave */
static void say_hello(void)
{
    up = 1;
    links++;
    connecting = 0;
    char hello[256];
    snprintf(hello, sizeof hello, "hello link=%d token=%s game=%s caps=shadowtrade.%d,shadowtrade-species.1,trade.1,evolve.1,trade-partner.1,arrive.1,relink.1,coop-host.1,coop-host.2", COLO_LINK_VERSION, token,
             COLO_XD ? "xd" : "colosseum", COLO_SHADOW_ENTRIES);
    colo_launcher_send(hello, NULL, 0);
    colo_log("launcher link: connected on port %u\n", port);
}

static void connect_launcher(void)
{
    tried = 1;
    if (!colo_launcher_wanted() || !sockets_ready()) return;
    sock = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { colo_log("launcher link: no socket\n"); sock = -1; return; }
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(sock, (struct sockaddr*)&to, sizeof to)) {
        colo_log("launcher link: can't reach the launcher on port %u: playing without it%s\n", port, link_file ? " (for now)" : "");
        close_link("not connected");
        return;
    }
    nonblocking();
    say_hello();
}

/* the link file's port:token, when it has one */
static int read_link_file(char* text, size_t n, u16* p, char* t, size_t tn)
{
    FILE* f = fopen(link_file, "rb");
    if (!f) return 0;
    const size_t got = fread(text, 1, n - 1, f);
    fclose(f);
    text[got] = 0;
    text[strcspn(text, "\r\n")] = 0;
    const char* colon = strchr(text, ':');
    const long v = atol(text);
    if (!colon || v <= 0 || v >= 65536 || !colon[1] || strlen(colon + 1) >= tn) return 0;
    *p = (u16)v;
    snprintf(t, tn, "%s", colon + 1);
    return 1;
}

/* not linked, with a link file: every few seconds, a look at it; a launcher there (new, or the same after 30 seconds)
 * gets a connect that never waits: the frame after, or a later one, says whether it took */
static void relink(void)
{
    if (connecting) {
        fd_set w, e;
        FD_ZERO(&w); FD_ZERO(&e);
        FD_SET(sock, &w); FD_SET(sock, &e);
        struct timeval zero = {0, 0};
        const int ready = select(sock + 1, NULL, &w, &e, &zero);
        if (ready == 0) {
            if (now_ms() - last_try_ms > 5000) close_link(NULL);
            return;
        }
        int err = 0;
#ifdef _WIN32
        int len = sizeof err;
#else
        socklen_t len = sizeof err;
#endif
        if (ready < 0 || FD_ISSET(sock, &e) || getsockopt(sock, SOL_SOCKET, SO_ERROR, (char*)&err, &len) || err) {
            close_link(NULL);
            return;
        }
        say_hello();
        return;
    }
    const u64 now = now_ms();
    if (now < next_look_ms) return;
    next_look_ms = now + LOOK_MS;
    char text[sizeof file_seen], t[sizeof token];
    u16 p;
    if (!read_link_file(text, sizeof text, &p, t, sizeof t)) return;
    if (!strcmp(text, file_seen) && now - last_try_ms < RETRY_SAME_MS) return;
    if (!sockets_ready()) return;
    snprintf(file_seen, sizeof file_seen, "%s", text);
    last_try_ms = now;
    port = p;
    snprintf(token, sizeof token, "%s", t);
    sock = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { sock = -1; return; }
    connecting = 1;   /* (until it is up: a failed try closes quietly) */
    nonblocking();
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (!connect(sock, (struct sockaddr*)&to, sizeof to)) { say_hello(); return; }   /* (at once: loopback can) */
#ifdef _WIN32
    const int pending = WSAGetLastError() == WSAEWOULDBLOCK;
#else
    const int pending = errno == EINPROGRESS || errno == EINTR;
#endif
    connecting = 1;
    if (!pending) close_link(NULL);
}

void colo_launcher_frame(void)
{
    { extern void colo_netcoop_link_frame(void); colo_netcoop_link_frame(); }
    if (!tried) connect_launcher();
    static u32 calls;
    static int heartbeat = -1;
    if (heartbeat < 0) heartbeat = getenv("COLO_LINK_LOG") != NULL;   /* test aid: a line every 300 calls */
    if (heartbeat && ++calls % 300 == 0) colo_log("launcher link: frame %u, up %d, queued %u\n", calls, up, out_len - out_at);
    if (!up && link_file) {
        relink();
        if (up) colo_log("launcher link: linked again (%s)\n", link_file);
    }
    if (!up) return;
    flush();
    receive();
}
