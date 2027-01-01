/*
 * ekit-web: a small web server for the page of the MODBUS RTU monitor, for a Raspberry Pi without Apache (#31)
 *
 *   ekit-web [PORT]      (default 80; run by ekit-web.service)
 *
 * The same addresses as ekit.apache.conf; GET and HEAD of these files, and it never writes a file:
 *   /ekit/  /ekit/regdefs.js  /ekit/timeline.html  /ekit/timeline.js  /ekit/sequence.js  /ekit/camera.js  /ekit/conditions.js     /usr/local/share/ekit/web
 *   /ekit/data/NAME.json         /run/ekit
 *   /ekit/rec/NAME.json  /ekit/rec/NAME.SECONDS.jsonl     /run/ekit/rec
 *   /ekit/defs/NAME.regs         /etc/ekit
 *   /ekit/cam/events.json  /ekit/cam/SECONDS.mmm/event.json  .../NNNN.jpg     /run/ekit-cam (#37)
 * POST /ekit/setting "NAME BAUD PARITY STOP" (or "NAME modbus", "NAME hart", "NAME unknown", "NAME on", "NAME off", "list", "cam ..": ekit-setting.sh) with the header "X-Ekit: 1" (so no page of another site can send it):
 *   handed to ekit-setting.socket (#33), its answer comes back. Under Apache this program does only that, as a CGI program.
 * NAME: letters, digits, "_", "-", ".", not "." first. One process, one answer for each connection.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define CONNS    32             /* at the same time; more wait in the backlog */
#define SECONDS  10             /* for a whole request and its answer */
#define FILE_MAX (4 << 20)

#ifndef EKIT_WEB
#define EKIT_WEB  "/usr/local/share/ekit/web/"
#define EKIT_DATA "/run/ekit/"
#define EKIT_DEFS "/etc/ekit/"
#define EKIT_SET  "/run/ekit-setting.sock"
#define EKIT_CAM  "/run/ekit-cam/"
#endif

struct conn
{
    int fd;                     /* -1: free */
    time_t end;
    size_t in;                  /* bytes of the request */
    char req[2048];
    char * out;                 /* the answer, NULL: the request is not complete */
    size_t len, sent;
    int closing;                /* all sent: wait for the end of the other side */
};

static time_t now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec;
}

/* the file for a path, NULL: none */
static const char * route(const char * path, char * file, size_t size)
{
    static const struct { const char * prefix, * dir, * suffix, * type; } dirs[] =
    {
        { "/ekit/data/", EKIT_DATA, ".json", "application/json" },
        { "/ekit/rec/",  EKIT_DATA "rec/", ".json",  "application/json" },
        { "/ekit/rec/",  EKIT_DATA "rec/", ".jsonl", "text/plain; charset=utf-8" },
        { "/ekit/defs/", EKIT_DEFS, ".regs", "text/plain; charset=utf-8" },
    };
    static const struct { const char * path, * file, * type; } pages[] =
    {
        { "/ekit/",              EKIT_WEB "timeline.html", "text/html; charset=utf-8" },
        { "/ekit/index.html",    EKIT_WEB "index.html",    "text/html; charset=utf-8" },
        { "/ekit/timeline.html", EKIT_WEB "timeline.html", "text/html; charset=utf-8" },
        { "/ekit/regdefs.js",    EKIT_WEB "regdefs.js",    "text/javascript; charset=utf-8" },
        { "/ekit/timeline.js",   EKIT_WEB "timeline.js",   "text/javascript; charset=utf-8" },
        { "/ekit/sequence.js",   EKIT_WEB "sequence.js",   "text/javascript; charset=utf-8" },
        { "/ekit/camera.js",     EKIT_WEB "camera.js",     "text/javascript; charset=utf-8" },
        { "/ekit/conditions.js", EKIT_WEB "conditions.js", "text/javascript; charset=utf-8" },
    };
    for(size_t i = 0; i < sizeof(pages) / sizeof(pages[0]); i ++)
    {
        if(strcmp(path, pages[i].path)) { continue; }
        snprintf(file, size, "%s", pages[i].file);
        return pages[i].type;
    }
    if(!strncmp(path, "/ekit/cam/", 10))
    {
        const char * f = path + 10, * digits = "0123456789"; size_t n = strlen(f);
        if(14 < n && '/' == f[14] && 10 == strspn(f, digits) && '.' == f[10] && 3 == strspn(f + 11, digits)) { f += 15; n -= 15; }
        else if(strcmp(f, "events.json")) { return NULL; }
        int jpg = 8 == n && 4 == strspn(f, digits) && !strcmp(f + 4, ".jpg");
        if(!jpg && strcmp(f, "event.json") && strcmp(path + 10, "events.json")) { return NULL; }
        snprintf(file, size, "%s%s", EKIT_CAM, path + 10);
        return jpg ? "image/jpeg" : "application/json";
    }
    for(size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i ++)
    {
        size_t p = strlen(dirs[i].prefix), s = strlen(dirs[i].suffix);
        if(strncmp(path, dirs[i].prefix, p)) { continue; }
        const char * name = path + p;
        size_t n = strlen(name);
        if(n <= s || 100 < n || '.' == name[0] || strcmp(name + n - s, dirs[i].suffix)) { continue; }
        for(const char * c = name; *c; c ++)
        {
            if(!isalnum((unsigned char)*c) && !strchr("_-.", *c)) { return NULL; }
        }
        snprintf(file, size, "%s%s", dirs[i].dir, name);
        return dirs[i].type;
    }
    return NULL;
}

static void answer(struct conn * c, const char * status, const char * type, const char * more, const char * body, size_t len, int head)
{
    char date[64], top[512];
    time_t t = time(NULL);
    struct tm tm;
    strftime(date, sizeof(date), "%a, %d %b %Y %H:%M:%S GMT", gmtime_r(&t, &tm));
    int n = snprintf(top, sizeof(top), "HTTP/1.1 %s\r\nDate: %s\r\nServer: ekit-web\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n%s\r\n", status, date, type, len, more);
    if(head) { len = 0; }
    c->out = malloc(n + len + 1);
    if(!c->out) { c->end = 0; return; }
    memcpy(c->out, top, n);
    if(len) { memcpy(c->out + n, body, len); }
    c->len = n + len;
}

/* read a whole regular file; NULL: none */
static char * load(const char * file, size_t * len)
{
    struct stat st;
    char * buf = NULL;
    int fd = open(file, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if(fd < 0) { return NULL; }
    if(0 == fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size <= FILE_MAX && NULL != (buf = malloc(st.st_size + 1)))
    {
        *len = 0;
        ssize_t r;
        while(*len < (size_t)st.st_size && 0 < (r = read(fd, buf + *len, st.st_size - *len))) { *len += r; }
    }
    close(fd);
    return buf;
}

/* hand "NAME BAUD PARITY STOP" to ekit-setting.socket; the status of the answer, its text in reply */
static const char * setting(const char * body, size_t len, char * reply, size_t size)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX, .sun_path = EKIT_SET };
    struct timeval limit = { 9, 0 };
    size_t n = 0;
    ssize_t r;
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
    if(s < 0 || connect(s, (struct sockaddr *)&a, sizeof(a)))
    {
        if(0 <= s) { close(s); }
        snprintf(reply, size, "error: ekit-setting.socket is not running\n");
        return "503 Service Unavailable";
    }
    if(send(s, body, len, MSG_NOSIGNAL) == (ssize_t)len && 0 == shutdown(s, SHUT_WR))
    {
        while(n < size - 1 && 0 < (r = recv(s, reply + n, size - 1 - n, 0))) { n += r; }
    }
    reply[n] = 0;
    close(s);
    if(!n) { snprintf(reply, size, "error: no answer\n"); return "503 Service Unavailable"; }
    return strncmp(reply, "ok", 2) ? "400 Bad Request" : "200 OK";
}

#define BODY_MAX  400
#define REPLY_MAX 4096
/* the length of the body of a POST; -1: none or too long */
static long body_len(const char * n)
{
    char * end;
    long v = n ? strtol(n, &end, 10) : 0;
    return 0 < v && v <= BODY_MAX ? v : -1;
}

/* a header of the request (before the empty line), NULL: none */
static const char * header(const char * req, const char * name)
{
    const char * h = strcasestr(req, name), * end = strstr(req, "\r\n\r\n");
    return h && end && h < end ? h + strlen(name) : NULL;
}

/* all of the request is there */
static int complete(const struct conn * c)
{
    const char * end = strstr(c->req, "\r\n\r\n");
    if(!end || strncmp(c->req, "POST ", 5)) { return NULL != end; }
    long n = body_len(header(c->req, "\r\nContent-Length:"));
    return n < 0 || (size_t)(end + 4 - c->req) + n <= c->in;
}

static void post(struct conn * c)
{
    char reply[REPLY_MAX];
    long n = body_len(header(c->req, "\r\nContent-Length:"));
    const char * own = header(c->req, "\r\nX-Ekit:");
    if(strncmp(c->req, "POST /ekit/setting ", 19)) { answer(c, "404 Not Found", "text/plain", "", "", 0, 0); return; }
    if(!own || 1 != atoi(own)) { answer(c, "403 Forbidden", "text/plain", "", "", 0, 0); return; }
    if(n < 0) { answer(c, "400 Bad Request", "text/plain", "", "", 0, 0); return; }
    const char * status = setting(strstr(c->req, "\r\n\r\n") + 4, n, reply, sizeof(reply));
    answer(c, status, "text/plain", "", reply, strlen(reply), 0);
}

/* under Apache: ScriptAlias /ekit/setting */
static int cgi(void)
{
    char body[BODY_MAX], reply[REPLY_MAX] = "";
    const char * method = getenv("REQUEST_METHOD"), * own = getenv("HTTP_X_EKIT"), * status;
    long n = body_len(getenv("CONTENT_LENGTH"));
    if(!method || strcmp(method, "POST")) { status = "405 Method Not Allowed"; }
    else if(!own || strcmp(own, "1"))     { status = "403 Forbidden"; }
    else if(n < 0 || fread(body, 1, n, stdin) != (size_t)n) { status = "400 Bad Request"; }
    else { status = setting(body, n, reply, sizeof(reply)); }
    printf("Status: %s\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\n\r\n%s", status, reply);
    return 0;
}

static void request(struct conn * c)
{
    if(!strncmp(c->req, "POST ", 5)) { post(c); return; }
    char file[256], * save, * method = strtok_r(c->req, " ", &save), * path = strtok_r(NULL, " \r\n", &save);
    int head = method && !strcmp(method, "HEAD");
    if(!method || !path || (!head && strcmp(method, "GET"))) { answer(c, "405 Method Not Allowed", "text/plain", "Allow: GET, HEAD, POST\r\n", "", 0, 0); return; }
    path[strcspn(path, "?")] = 0;
    if(!strcmp(path, "/") || !strcmp(path, "/ekit")) { answer(c, "302 Found", "text/plain", "Location: /ekit/\r\n", "", 0, head); return; }
    const char * type = route(path, file, sizeof(file));
    size_t len = 0;
    char * body = type ? load(file, &len) : NULL;
    if(body) { answer(c, "200 OK", type, "", body, len, head); }
    else     { answer(c, "404 Not Found", "text/plain", "", "not found\n", 10, head); }
    free(body);
}

static void drop(struct conn * c)
{
    close(c->fd);
    free(c->out);
    c->out = NULL;
    c->fd  = -1;
}

static void serve(struct conn * c)
{
    if(!c->out)
    {
        ssize_t r = recv(c->fd, c->req + c->in, sizeof(c->req) - 1 - c->in, 0);
        if(r < 0 && (EAGAIN == errno || EINTR == errno)) { return; }
        if(r <= 0) { drop(c); return; }
        c->in += r;
        c->req[c->in] = 0;
        if(strlen(c->req) != c->in) { answer(c, "400 Bad Request", "text/plain", "", "", 0, 0); }
        else if(complete(c)) { request(c); }
        else if(c->in == sizeof(c->req) - 1) { answer(c, "431 Request Header Fields Too Large", "text/plain", "", "", 0, 0); }
        if(!c->out) { return; }
    }
    if(c->closing)
    {   /* read the rest first: a close with unread data would cut the answer off (RST) */
        char rest[1024];
        ssize_t r = recv(c->fd, rest, sizeof(rest), 0);
        if(0 == r || (r < 0 && EAGAIN != errno && EINTR != errno)) { drop(c); }
        return;
    }
    ssize_t w = send(c->fd, c->out + c->sent, c->len - c->sent, MSG_NOSIGNAL);
    if(w < 0 && (EAGAIN == errno || EINTR == errno)) { return; }
    if(w < 0) { drop(c); return; }
    c->sent += w;
    if(c->sent == c->len) { shutdown(c->fd, SHUT_WR); c->closing = 1; }
}

int main(int argc, char * argv[])
{
    if(getenv("GATEWAY_INTERFACE")) { return cgi(); }
    static struct conn conns[CONNS];
    struct pollfd p[CONNS + 1];
    int port = 1 < argc ? atoi(argv[1]) : 80, on = 1, off = 0;
    struct sockaddr_in6 a = { .sin6_family = AF_INET6, .sin6_port = htons(port) };      /* and IPv4 */
    int s = socket(AF_INET6, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if(port <= 0 || 65535 < port) { fprintf(stderr, "usage: ekit-web [PORT]\n"); return 2; }
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, &off, sizeof(off));
    if(s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) || listen(s, 64)) { perror("ekit-web"); return 1; }
    for(int i = 0; i < CONNS; i ++) { conns[i].fd = -1; }
    for(;;)
    {
        int used = 0;
        for(int i = 0; i < CONNS; i ++)
        {
            struct conn * c = &conns[i];
            p[i] = (struct pollfd){ c->fd, (c->out && !c->closing) ? POLLOUT : POLLIN, 0 };
            used += 0 <= c->fd;
        }
        p[CONNS] = (struct pollfd){ used < CONNS ? s : -1, POLLIN, 0 };
        if(poll(p, CONNS + 1, used ? 1000 : -1) < 0 && EINTR != errno) { perror("poll"); return 1; }
        time_t t = now();
        for(int i = 0; i < CONNS; i ++)
        {
            struct conn * c = &conns[i];
            if(0 <= c->fd && p[i].fd == c->fd && p[i].revents) { serve(c); }
            if(0 <= c->fd && c->end <= t) { drop(c); }
        }
        for(int i = 0; i < CONNS && (p[CONNS].revents & POLLIN); i ++)
        {
            if(0 <= conns[i].fd) { continue; }
            int fd = accept4(s, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if(fd < 0) { break; }
            conns[i] = (struct conn){ .fd = fd, .end = t + SECONDS };
        }
    }
}
