/* ekit-cam: keep the last seconds of a camera in RAM and save those around a problem that a monitor recorded (#37)
 *   gcc -O2 -Wall -Wextra -o ekit-cam ekit-cam.c
 *   ekit-cam [-d /dev/video0] [-s 1280x720] [-f FPS] [-b SEC] [-a SEC] [-i SEC] [-m MB] [-t crc,exception,noanswer] [-w SEC] [-R RULE].. [-r DIR] [-o DIR] [-n COUNT]
 * -b, -a: seconds before and after the problem (5, 5)   -f: pictures kept a second (15)   -i: s from the end of one event to the next (30)
 * -m: MB of all events, the oldest are deleted (300)    -n: end after COUNT events       -r: the recording of the monitors (/run/ekit/rec)
 * -t: what is a problem. noanswer: a request (its time is that of the problem) and then the next request, no frame, or its answer later than
 *   -w seconds (1). Not: a broadcast (slave 0), a damaged or unknown frame in between, function codes that the monitor does not know.
 * -R PORT,HR:S1:100[,FORMAT[,swap|swap2]],CONDITION: a register (HR, IR; S: the slave) whose value starts to meet the condition is a problem too
 *   (at most 32 of them; no blanks). FORMAT as in the register definitions of the page: W (the default), S, D, I, F, Q, J, V, small letters:
 *   the bytes the other way round. CONDITION: >N >=N <N <=N ==N !=N, or change. The value is read or written (FC06, FC16); its first one
 *   is no problem. Example: -R ttyAMA0,HR:S1:100,F,>=25.5 -R ttyAMA0,IR:S2:256,change
 * The camera has to give MJPEG: a picture is written as it comes. Nothing is written without a problem.
 * -o DIR (/run/ekit-cam): SECONDS.mmm/NNNN.jpg and event.json: {"id","time","first","last","pictures","port","kind","hex","more","frames":
 *   [["0000.jpg",seconds],..]}, and events.json: all events without their frames. Everyone can read them (for the web page).
 * The monitors write their recording once a second: a problem is seen up to about 2 s late, its pictures are still in RAM. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SLOTS 1024
#define PORTS 16
#define RULES 32
struct pic  { double t; size_t n, cap; uint8_t * p; };
struct port { char name[64]; long sec; off_t pos; char id[64]; double t; char kind[32], hex[2100], tail[17]; int fc, slave, start, count; };     /* t: a request without an answer yet, 0: none; fc ..: the read request just before, 0: none */
struct rule { char port[64], text[48], cond[32]; int ir, slave, start, n, swap, known, was; char fmt, op; double v; uint16_t w[4]; unsigned met; };
static struct pic  ring[SLOTS];
static unsigned    head;                                /* pictures so far: the newest is ring[(head - 1) % SLOTS] */
static struct port ports[PORTS];
static int         nports;
static struct rule rules[RULES];
static int         nrules;
static const char * rec = "/run/ekit/rec", * out = "/run/ekit-cam";
static double      before = 5, after = 5, idle = 30, fps = 15, late = 1;
static long        maxmb = 300;
static int         on_crc = 1, on_exc = 1, on_ans = 1;
static volatile sig_atomic_t quit;
static struct { int on, more; double t; char port[64], kind[112], hex[2100]; } ev;
static double      ended;                               /* the end of the last event */
static unsigned    joined, skipped, silent;

static void stop(int s) { (void)s; quit = 1; }
static double now(clockid_t c) { struct timespec t; clock_gettime(c, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void die(const char * s) { fprintf(stderr, "ekit-cam: %s: %s\n", s, strerror(errno)); exit(1); }

/* two or more whole frames in one: gaps near the limit of the line, no problem of the devices */
static int whole(const uint8_t * b, int n)
{
    static uint8_t ok[1024];
    if(n >= (int)sizeof ok) { return 0; }
    memset(ok, 0, n + 1); ok[0] = 1;
    for(int i = 0; i < n; i++)
    {
        if(!ok[i]) { continue; }
        uint16_t c = 0xFFFF;
        for(int j = i; j < n; j++)
        {
            c ^= b[j]; for(int k = 0; k < 8; k++) { c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; }
            if(c == 0 && j - i >= 3) { ok[j + 1] = 1; }  /* the CRC of a frame with its CRC is 0 */
        }
    }
    return ok[n];
}

static void problem(const char * port, const char * kind, const char * hex, double t)
{
    if(ev.on && t <= ev.t + after) { ev.more++; return; }
    if(ev.on || t < ended + idle) { skipped++; return; }
    ev.on = 1; ev.more = 0; ev.t = t;
    snprintf(ev.port, sizeof ev.port, "%s", port); snprintf(ev.kind, sizeof ev.kind, "%s", kind); snprintf(ev.hex, sizeof ev.hex, "%s", hex);
}

static void unanswered(struct port * p)
{
    char kind[32]; snprintf(kind, sizeof kind, "no answer %.4s", p->kind + 9);    /* "request  FC03", "write    FC06" */
    double t = p->t; p->t = 0; silent++; problem(p->name, kind, p->hex, t);
}

/* a frame of the port: is it the answer to the request before it? */
static void answer(struct port * p, const char * kind, const char * hex, double t)
{
    int req = !strncmp(kind, "request", 7) || !strncmp(kind, "write", 5), ans = !strncmp(kind, "response", 8) || !strncmp(kind, "exception", 9);
    if(p->t > 0 && (req || (ans && !strncmp(hex, p->hex, 2) && t - p->t > late))) { unanswered(p); }
    p->t = 0;
    /* a write joined with the frame before it is a CRC error to the monitor, and the echo of FC06 then the write: no answer is due to it */
    int echo = req && p->tail[0] && !strcmp(hex, p->tail);
    size_t n = strlen(hex); snprintf(p->tail, sizeof p->tail, "%s", !strncmp(kind, "CRC", 3) && n > 16 ? hex + n - 16 : "");
    if(req && !echo && strncmp(hex, "00", 2)) { p->t = t; snprintf(p->kind, sizeof p->kind, "%s", kind); snprintf(p->hex, sizeof p->hex, "%s", hex); }
}

/* PORT,HR:S1:100[,FORMAT[,swap|swap2]],CONDITION; 0: not understood */
static int rule(const char * arg)
{
    char b[200], * save = 0, * f[6], * e; int n = 0, k = 0; if(nrules == RULES || strlen(arg) >= sizeof b) { return 0; }
    struct rule * r = &rules[nrules]; memset(r, 0, sizeof *r); r->fmt = 'W'; r->n = 1; snprintf(b, sizeof b, "%s", arg);
    for(char * t = strtok_r(b, ",", &save); t; t = strtok_r(0, ",", &save)) { if(n == 5) { return 0; } f[n++] = t; }
    if(n < 3 || strlen(f[0]) >= sizeof r->port || strlen(f[1]) >= sizeof r->text || strlen(f[n - 1]) >= sizeof r->cond) { return 0; }
    strcpy(r->port, f[0]); strcpy(r->text, f[1]); strcpy(r->cond, f[n - 1]);
    char kind[3]; if(sscanf(f[1], "%2[HIRhir]:%*1[Ss]%3d:%n", kind, &r->slave, &k) != 2 || !k || !isdigit((unsigned char)f[1][k])) { return 0; }
    r->ir = !strcasecmp(kind, "IR"); if(!r->ir && strcasecmp(kind, "HR")) { return 0; }
    long a = strtol(f[1] + k, &e, strncasecmp(f[1] + k, "0x", 2) ? 10 : 16); if(*e || a > 0xFFFF || r->slave < 1 || r->slave > 255) { return 0; }
    if(n > 3)
    {
        r->fmt = f[2][0]; if(f[2][1] || !strchr("WSDIFQJVwsdifqjv", r->fmt)) { return 0; }
        r->n = strchr("WSws", r->fmt) ? 1 : strchr("DIFdif", r->fmt) ? 2 : 4;
    }
    if(n > 4) { r->swap = !strcmp(f[3], "swap") ? 1 : !strcmp(f[3], "swap2") ? 2 : 0; if(!r->swap) { return 0; } }
    r->start = a; if(a + r->n > 0x10000) { return 0; }
    const char * c = r->cond; if(!strcmp(c, "change")) { r->op = 'c'; nrules++; return 1; }
    r->op = c[0]; if(!strchr("<>=!", c[0])) { return 0; }
    if(c[1] == '=') { r->op = c[0] == '>' ? 'g' : c[0] == '<' ? 'l' : c[0]; c += 2; } else if(c[0] == '!' || c[0] == '=') { return 0; } else { c++; }
    r->v = strtod(c, &e); if(!*c || isspace((unsigned char)*c) || *e || r->v != r->v) { return 0; }
    nrules++; return 1;
}

static double value(const struct rule * r)
{
    uint16_t w[4]; uint64_t x = 0; uint32_t y; float f; double d; int n = r->n;
    for(int i = 0; i < n; i++) { w[i] = n == 1 ? r->w[i] : r->swap == 1 ? r->w[n - 1 - i] : r->swap == 2 ? r->w[i ^ 1] : r->w[i]; }
    for(int i = 0; i < n; i++) { uint16_t z = islower((unsigned char)r->fmt) ? (uint16_t)(w[n - 1 - i] << 8 | w[n - 1 - i] >> 8) : w[i]; x = x << 16 | z; }
    switch(toupper((unsigned char)r->fmt))
    {
    case 'S': return (int16_t)x;  case 'I': return (int32_t)x;  case 'J': return (double)(int64_t)x;
    case 'F': y = (uint32_t)x; memcpy(&f, &y, 4); return f;     case 'V': memcpy(&d, &x, 8); return d;
    }
    return (double)x;
}

/* count registers from start on, hex: 4 digits each, read or written; slave 0: written to all of them */
static void registers(struct port * p, int ir, int slave, int start, int count, const char * hex, const char * frame, double t)
{
    for(int k = 0; k < nrules; k++)
    {
        struct rule * r = &rules[k]; uint16_t w[4] = { 0 };
        if(r->ir != ir || (slave && r->slave != slave) || r->start < start || r->start + r->n > start + count || strcmp(r->port, p->name)) { continue; }
        for(int i = 0; i < r->n; i++) { unsigned v = 0; sscanf(hex + 4 * (r->start - start + i), "%4x", &v); w[i] = v; }
        int chg = memcmp(w, r->w, sizeof w) != 0, is = 0; memcpy(r->w, w, sizeof w); double v = value(r);
        switch(r->op)
        {
        case '>': is = v > r->v; break;   case 'g': is = v >= r->v; break;  case '<': is = v < r->v; break;  case 'l': is = v <= r->v; break;
        case '=': is = v == r->v; break;  case '!': is = v != r->v; break;  case 'c': is = chg; break;
        }
        if(r->known && is && (!r->was || r->op == 'c'))
        {
            char kind[112]; snprintf(kind, sizeof kind, "%s = %.*g (%s)", r->text, toupper((unsigned char)r->fmt) == 'F' ? 7 : 15, v, r->cond);
            r->met++; problem(p->name, kind, frame, t);
        }
        r->known = 1; r->was = is;
    }
}

/* the registers of a frame. An answer belongs to the request just before it: with a damaged frame in between it is not known to which one */
static void values(struct port * p, const char * kind, const char * hex, double t)
{
    unsigned s, fc, a, c, n; int had = p->fc; size_t len = strlen(hex); p->fc = 0;
    if(sscanf(hex, "%2x%2x", &s, &fc) != 2) { return; }
    if(!strncmp(kind, "request", 7)) { if((fc == 3 || fc == 4) && sscanf(hex + 4, "%4x%4x", &a, &c) == 2) { p->fc = fc; p->slave = s; p->start = a; p->count = c; } }
    else if(!strncmp(kind, "response", 8)) { if(had && had == (int)fc && p->slave == (int)s && sscanf(hex + 4, "%2x", &n) == 1 && (int)n == 2 * p->count && len >= 6 + 2 * n) { registers(p, fc == 4, s, p->start, p->count, hex + 6, hex, t); } }
    else if(!strncmp(kind, "write", 5))
    {
        if(fc == 6 && len >= 12 && sscanf(hex + 4, "%4x", &a) == 1) { registers(p, 0, s, a, 1, hex + 8, hex, t); }
        if(fc == 16 && sscanf(hex + 4, "%4x%4x", &a, &c) == 2 && len >= 14 + 4 * (size_t)c) { registers(p, 0, s, a, c, hex + 14, hex, t); }
    }
}

/* no frame at all after a request: the recording is written once a second and a frame when it has ended (256 bytes at 1200: 2.4 s), so 4 s
 * more. Only while the monitor runs: it writes DIR/../PORT.json every second. */
#define QUIET 4
static void quiet(struct port * p)
{
    char path[512]; struct stat s; double t = now(CLOCK_REALTIME);
    if(p->t <= 0 || t < p->t + late + QUIET) { return; }
    snprintf(path, sizeof path, "%s/../%.63s.json", rec, p->name);
    if(stat(path, &s) || t - s.st_mtime > 5) { p->t = 0; return; }
    unanswered(p);
}

/* a line of the recording: [number,"date","kind","hex",seconds] */
static void line(struct port * p, const char * l)
{
    static char kind[32], hex[2100]; double t; static uint8_t b[1050]; int n = 0;
    if(l[0] == '{')                                      /* the monitor: another one has not seen the answer */
    {
        char id[64]; snprintf(id, sizeof id, "%.63s", l); if(p->id[0] && strcmp(id, p->id)) { p->t = 0; p->fc = 0; }
        memcpy(p->id, id, sizeof id);
        return;
    }
    if(sscanf(l, "[%*d,\"%*[^\"]\",\"%31[^\"]\",\"%2099[0-9A-Fa-f]\",%lf]", kind, hex, &t) != 3) { return; }
    if(on_ans) { answer(p, kind, hex, t); }
    if(nrules) { values(p, kind, hex, t); }
    int crc = !strncmp(kind, "CRC", 3), exc = !strncmp(kind, "exception", 9);
    if(!(crc && on_crc) && !(exc && on_exc)) { return; }
    if(crc)
    {
        for(unsigned v; hex[2 * n] && hex[2 * n + 1] && sscanf(hex + 2 * n, "%2x", &v) == 1; n++) { b[n] = v; }
        if(whole(b, n)) { joined++; return; }
    }
    problem(p->name, kind, hex, t);
}

/* read what is new in PORT.SECONDS.jsonl, whole lines only */
static void follow(struct port * p)
{
    char path[512]; static char buf[1 << 16];
    snprintf(path, sizeof path, "%s/%s.%ld.jsonl", rec, p->name, p->sec);
    int f = open(path, O_RDONLY | O_CLOEXEC); if(f < 0) { return; }
    for(ssize_t n; (n = pread(f, buf, sizeof buf - 1, p->pos)) > 0; )
    {
        buf[n] = 0; char * s = buf, * e;
        for(; (e = strchr(s, '\n')); s = e + 1) { *e = 0; line(p, s); }
        if(s == buf) { break; }
        p->pos += s - buf;
    }
    close(f);
}

static int num(const void * a, const void * b) { long x = *(const long *)a, y = *(const long *)b; return (x > y) - (x < y); }

static void scan(int first)
{
    static struct { char name[64]; long sec; } f[PORTS * 130]; int n = 0; struct dirent * d;
    DIR * r = opendir(rec); if(!r) { return; }
    while((d = readdir(r)) && n < (int)(sizeof f / sizeof *f))
        if(sscanf(d->d_name, "%63[^.].%ld.json%*1[l]", f[n].name, &f[n].sec) == 2 && f[n].name[0] != '.' && strstr(d->d_name, ".jsonl")) { n++; }
    closedir(r);
    for(int i = 0; i < n; i++)
    {
        int k = 0; while(k < nports && strcmp(ports[k].name, f[i].name)) { k++; }
        if(k < nports || k == PORTS) { continue; }
        struct port * p = &ports[nports++]; memset(p, 0, sizeof *p); memcpy(p->name, f[i].name, sizeof p->name);
        if(first)                                       /* only what comes from now on */
        {
            for(int j = 0; j < n; j++) { if(!strcmp(f[j].name, p->name) && f[j].sec > p->sec) { p->sec = f[j].sec; } }
            char path[512]; struct stat s; snprintf(path, sizeof path, "%s/%s.%ld.jsonl", rec, p->name, p->sec);
            p->pos = stat(path, &s) ? 0 : s.st_size;
        }
    }
    for(int k = 0; k < nports; k++)
    {
        long next[130]; int m = 0;
        follow(&ports[k]);
        for(int i = 0; i < n && m < 130; i++) { if(!strcmp(f[i].name, ports[k].name) && f[i].sec > ports[k].sec) { next[m++] = f[i].sec; } }
        qsort(next, m, sizeof *next, num);
        for(int i = 0; i < m; i++) { ports[k].sec = next[i]; ports[k].pos = 0; follow(&ports[k]); }
        quiet(&ports[k]);
    }
}

static long long dirsize(const char * dir, int del)
{
    long long sum = 0; struct dirent * d; char path[1024]; struct stat s; DIR * r = opendir(dir); if(!r) { return 0; }
    while((d = readdir(r)))
    {
        if(d->d_name[0] == '.') { continue; }
        snprintf(path, sizeof path, "%s/%s", dir, d->d_name);
        if(!stat(path, &s) && S_ISREG(s.st_mode)) { sum += s.st_size; if(del) { unlink(path); } }
    }
    closedir(r); if(del) { rmdir(dir); }
    return sum;
}

/* the oldest events are deleted until need bytes fit; only directories named SECONDS.mmm */
static void room(long long need)
{
    for(;;)
    {
        long long sum = need; char old[256] = ""; struct dirent * d; char path[1024]; DIR * r = opendir(out); if(!r) { return; }
        while((d = readdir(r)))
        {
            int n = 0; if(sscanf(d->d_name, "%*10[0-9].%*3[0-9]%n", &n) || n != 14 || d->d_name[n]) { continue; }
            snprintf(path, sizeof path, "%s/%s", out, d->d_name); sum += dirsize(path, 0);
            if(!old[0] || strcmp(d->d_name, old) < 0) { snprintf(old, sizeof old, "%s", d->d_name); }
        }
        closedir(r);
        if(sum <= maxmb * 1000000LL || !old[0]) { return; }
        snprintf(path, sizeof path, "%s/%s", out, old); dirsize(path, 1);
    }
}

static int text(const void * a, const void * b) { return strcmp(a, b); }

/* events.json: the first line of every event.json without its frames */
static void list(void)
{
    static char id[1000][16]; int n = 0; struct dirent * d; char path[600], done[600]; static char l[4096]; DIR * r = opendir(out); if(!r) { return; }
    while((d = readdir(r)) && n < 1000) { if(strlen(d->d_name) == 14 && d->d_name[10] == '.' && isdigit((unsigned char)d->d_name[0])) { memcpy(id[n++], d->d_name, 15); } }
    closedir(r); qsort(id, n, sizeof *id, text);
    snprintf(path, sizeof path, "%s/.events", out); FILE * o = fopen(path, "w"); if(!o) { perror(path); return; }
    fprintf(o, "{\"version\":1,\"events\":["); int some = 0;
    for(int i = 0; i < n; i++)
    {
        snprintf(done, sizeof done, "%s/%.14s/event.json", out, id[i]); FILE * f = fopen(done, "r"); if(!f) { continue; }
        char * e = fgets(l, sizeof l, f) ? strstr(l, ",\"frames\":[") : 0; fclose(f); if(!e) { continue; }
        *e = 0; fprintf(o, "%s\n%s}", some ? "," : "", l); some = 1;
    }
    fprintf(o, "\n]}\n"); snprintf(done, sizeof done, "%s/events.json", out);
    if(fclose(o) || rename(path, done)) { perror(done); }
}

static int save(void)
{
    char dir[600], path[700]; int n = 0; long long sum = 0; double t0 = now(CLOCK_MONOTONIC), first = 0, last = 0;
    unsigned i, all = 0, from = head > SLOTS ? head - SLOTS : 0;
#define IN(q) ((q)->t >= ev.t - before && (q)->t <= ev.t + after)
    for(i = from; i < head; i++) { struct pic * q = &ring[i % SLOTS]; if(IN(q)) { sum += q->n; if(!all++) { first = q->t; } last = q->t; } }
    if(!all) { return 0; }
    room(sum);
    snprintf(dir, sizeof dir, "%s/%.3f", out, ev.t); if(mkdir(dir, 0755) && errno != EEXIST) { perror(dir); return 0; }
    snprintf(path, sizeof path, "%s/.event", dir); FILE * j = fopen(path, "w"); if(!j) { perror(path); return 0; }
    fprintf(j, "{\"id\":\"%.3f\",\"time\":%.6f,\"first\":%.6f,\"last\":%.6f,\"pictures\":%u,\"port\":\"%s\",\"kind\":\"%s\",\"hex\":\"%s\",\"more\":%d,\"frames\":[", ev.t, ev.t, first, last, all, ev.port, ev.kind, ev.hex, ev.more);
    for(i = from; i < head; i++)
    {
        struct pic * q = &ring[i % SLOTS]; if(!IN(q)) { continue; }
        snprintf(path, sizeof path, "%s/%04d.jpg", dir, n); FILE * f = fopen(path, "w");
        if(!f || fwrite(q->p, 1, q->n, f) != q->n) { perror(path); if(f) { fclose(f); } break; }
        if(fclose(f)) { perror(path); break; }
        fprintf(j, "%s\n[\"%04d.jpg\",%.6f]", n ? "," : "", n, q->t); n++;
    }
    fprintf(j, "\n]}\n"); char done[700]; snprintf(path, sizeof path, "%s/.event", dir); snprintf(done, sizeof done, "%s/event.json", dir);
    if(fclose(j) || rename(path, done)) { perror(done); }
    list();
    printf("%s: %s %s, %d more, %d pictures, %.1f MB, written in %.0f ms\n", dir, ev.port, ev.kind, ev.more, n, sum / 1e6, 1000 * (now(CLOCK_MONOTONIC) - t0)); fflush(stdout);
    return 1;
}

int main(int argc, char ** argv)
{
    const char * dev = "/dev/video0"; int w = 1280, h = 720, o, count = 0, events = 0, k;
    while((o = getopt(argc, argv, "d:s:f:b:a:i:m:t:w:R:r:o:n:")) != -1) switch(o)
    {
    case 'd': dev = optarg; break;            case 's': if(sscanf(optarg, "%dx%d", &w, &h) != 2) { goto usage; } break;
    case 'f': fps = atof(optarg); break;      case 'b': before = atof(optarg); break;   case 'a': after = atof(optarg); break;
    case 'i': idle = atof(optarg); break;     case 'm': maxmb = atol(optarg); break;    case 'n': count = atoi(optarg); break;
    case 't': on_crc = !!strstr(optarg, "crc"); on_exc = !!strstr(optarg, "exception"); on_ans = !!strstr(optarg, "noanswer"); break;
    case 'w': late = atof(optarg); break;
    case 'R': if(!rule(optarg)) { fprintf(stderr, "ekit-cam: -R %s: PORT,HR:S1:100[,FORMAT[,swap|swap2]],CONDITION (%d at most)\n", optarg, RULES); return 2; } break;
    case 'r': rec = optarg; break;            case 'o': out = optarg; break;
    default: usage: fprintf(stderr, "usage: see the top of ekit-cam.c\n"); return 2;
    }
    if(fps <= 0 || before < 0 || after < 0 || late <= 0 || (before + after + late + 5) * fps > SLOTS) { fprintf(stderr, "ekit-cam: too many pictures: (before + after + w + 5) * fps is %d at most\n", SLOTS); return 2; }
    signal(SIGINT, stop); signal(SIGTERM, stop); umask(022);
    if(mkdir(out, 0755) && errno != EEXIST) { die(out); }
    int fd = open(dev, O_RDWR | O_NONBLOCK | O_CLOEXEC); if(fd < 0) { die(dev); }
    struct v4l2_format f = { .type = V4L2_BUF_TYPE_VIDEO_CAPTURE }; f.fmt.pix.width = w; f.fmt.pix.height = h; f.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
    if(ioctl(fd, VIDIOC_S_FMT, &f)) { die("format"); }
    if(f.fmt.pix.pixelformat != V4L2_PIX_FMT_MJPEG) { fprintf(stderr, "ekit-cam: %s gives no MJPEG\n", dev); return 1; }
    struct v4l2_requestbuffers q = { .count = 8, .type = f.type, .memory = V4L2_MEMORY_MMAP }; if(ioctl(fd, VIDIOC_REQBUFS, &q)) { die("buffers"); }
    void * m[32]; size_t len[32]; if(q.count > 32 || q.count < 2) { fprintf(stderr, "ekit-cam: %u buffers\n", q.count); return 1; }
    for(unsigned i = 0; i < q.count; i++)
    {
        struct v4l2_buffer b = { .index = i, .type = f.type, .memory = V4L2_MEMORY_MMAP }; if(ioctl(fd, VIDIOC_QUERYBUF, &b)) { die("buffer"); }
        len[i] = b.length; m[i] = mmap(0, b.length, PROT_READ, MAP_SHARED, fd, b.m.offset); if(m[i] == MAP_FAILED || ioctl(fd, VIDIOC_QBUF, &b)) { die("buffer"); }
    }
    k = f.type; if(ioctl(fd, VIDIOC_STREAMON, &k)) { die("start"); }
    printf("%s %ux%u MJPEG, %g a second kept, %g s before, %g s after\n", dev, f.fmt.pix.width, f.fmt.pix.height, fps, before, after); fflush(stdout);
    room(0); list(); scan(1); double look = now(CLOCK_MONOTONIC), next = 0; unsigned bad = 0, seen = 0;
    while(!quit)
    {
        struct pollfd p = { .fd = fd, .events = POLLIN }; int r = poll(&p, 1, 3000);
        if(r < 0) { if(errno == EINTR) { continue; } die("poll"); }
        if(r == 0) { fprintf(stderr, "ekit-cam: no picture for 3 s\n"); return 1; }
        struct v4l2_buffer b = { .type = f.type, .memory = V4L2_MEMORY_MMAP };
        if(ioctl(fd, VIDIOC_DQBUF, &b)) { if(errno == EAGAIN) { continue; } die("picture"); }
        const uint8_t * s = m[b.index]; double t = b.timestamp.tv_sec + b.timestamp.tv_usec / 1e6; seen++;
        if((b.flags & V4L2_BUF_FLAG_ERROR) || b.bytesused < 4 || b.bytesused > len[b.index] || s[0] != 0xFF || s[1] != 0xD8) { bad++; }
        else if(t >= next)
        {
            next = (next > 0 && t - next < 1 / fps) ? next + 1 / fps : t + 1 / fps;
            struct pic * c = &ring[head % SLOTS];
            if(c->cap < b.bytesused) { uint8_t * z = realloc(c->p, b.bytesused + 4096); if(!z) { die("memory"); } c->p = z; c->cap = b.bytesused + 4096; }
            memcpy(c->p, s, b.bytesused); c->n = b.bytesused; c->t = t + now(CLOCK_REALTIME) - now(CLOCK_MONOTONIC); head++;
            /* older than needed: the memory of the slot is used again, so the ring takes no more than this */
            for(unsigned i = head > SLOTS ? head - SLOTS : 0; i < head; i++)
            {
                struct pic * e = &ring[i % SLOTS]; if(!e->p) { continue; }
                if(e->t > c->t - before - after - late - 5) { break; }
                struct pic * n = &ring[head % SLOTS]; if(!n->p) { n->p = e->p; n->cap = e->cap; } else { free(e->p); } e->p = 0; e->cap = e->n = 0; e->t = 0;
            }
        }
        if(ioctl(fd, VIDIOC_QBUF, &b)) { die("buffer"); }
        if(now(CLOCK_MONOTONIC) - look >= 0.25) { look = now(CLOCK_MONOTONIC); scan(0); }
        if(ev.on && head && ring[(head - 1) % SLOTS].t > ev.t + after + 1.5)    /* 1.5 s: the problems of the last second are in the recording */
        {
            if(save()) { events++; } ended = ev.t + after; ev.on = 0;
            if(count && events >= count) { break; }
        }
    }
    if(ev.on && save()) { events++; }                   /* stopped before its end: what there is */
    printf("pictures %u, bad %u, events %d, joined frames left out %u, problems too soon after an event %u, requests without an answer %u\n", seen, bad, events, joined, skipped, silent);
    for(int i = 0; i < nrules; i++) { printf("%s %s %c %s: met %u times%s\n", rules[i].port, rules[i].text, rules[i].fmt, rules[i].cond, rules[i].met, rules[i].known ? "" : ", never seen"); }
    k = f.type; ioctl(fd, VIDIOC_STREAMOFF, &k);
    return 0;
}
