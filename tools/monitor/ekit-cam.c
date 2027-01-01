/* ekit-cam: keep the last seconds of a camera in RAM and save those around a problem that a monitor recorded (#37)
 *   gcc -O2 -Wall -Wextra -o ekit-cam ekit-cam.c
 *   ekit-cam [-d /dev/video0] [-s 1280x720] [-f FPS] [-b SEC] [-a SEC] [-i SEC] [-m MB] [-t crc,exception,noanswer] [-w SEC] [-R RULE].. [-P REGEX].. [-c FILE] [-r DIR] [-o DIR] [-n COUNT]
 *   ekit-cam -C FILE: is every line of FILE understood? The first one that is not, else nothing
 * -b, -a: seconds before and after the problem (5, 5)   -f: pictures kept a second (15)   -i: s from the end of one event to the next (30)
 * -m: MB of all events, the oldest are deleted (300)    -n: end after COUNT events       -r: the recording of the monitors (/run/ekit/rec)
 * -t: what is a problem. noanswer: a request (its time is that of the problem) and then the next request, no frame, or its answer later than
 *   -w seconds (1) after its end. Not: a broadcast (slave 0), a damaged or unknown frame in between, function codes that the monitor does not know.
 * -R PORT,HR:S1:100[,FORMAT[,swap|swap2]],CONDITION: a register (HR, IR; S: the slave) whose value starts to meet the condition is a problem too
 *   (at most 32 of them; no blanks). FORMAT as in the register definitions of the page: W (the default), S, D, I, F, Q, J, V, small letters:
 *   the bytes the other way round. CONDITION: >N >=N <N <=N ==N !=N, A..B (outside of A to B, NaN too),
 *   &N (one of these bits goes on, W, S, D, I), or change. The value is read or written (FC06, FC16); its first one
 *   is no problem, but a bit of &N that is on in it is. Example: -R ttyAMA0,HR:S1:100,F,>=25.5 -R ttyAMA0,IR:S2:256,change
 *   A HART port (#29; the monitor calls its frames "HART ..."): -R PORT,HART:[A3:]C200[/01FF]:D4[,FORMAT[,swap|swap2]],CONDITION: A: the polling
 *   address, or the 5 byte address as 10 hex digits as on the page (none: every device), C: the command (C*: every one), /: only when the
 *   data of the request starts with these bytes, then the byte: S0, S1 status, D0.. data of the response after the status (a burst too),
 *   Q0.. data of the request. FORMAT also B (8 bits, the default) and C (with sign). Each device and command has a state of its own.
 *   crc: also a wrong check byte and a frame that was cut off; noanswer: 4 s at least. -P: the frame without the preamble and the check byte.
 * -P PORT,REGEX: a frame that matches the extended regular expression is a problem too (at most 32; PORT *: all ports; no blanks, \ or ").
 *   The text is the frame in hex digits without its CRC, e.g. 0106012C0005; small letters too. A match starts at a whole byte. A response
 *   FC03 / FC04 that matches counts once until the response to the same request does not match any more, any other frame every time; the
 *   echo of FC06 not. Example: -P ttyAMA0,^0106012C -P *,^..10.*DEAD
 * -c FILE (/etc/ekit/camera.rules): more of them, one a line, read again when the file changes (the web page writes it):
 *   "R RULE [NAME]", "P PORT,REGEX [NAME]", "T crc,exception,noanswer" (instead of -t; "T none"). NAME: what the problem is called.
 * The camera has to give MJPEG: a picture is written as it comes. Nothing is written without a problem.
 * -o DIR (/run/ekit-cam): SECONDS.mmm/NNNN.jpg and event.json: {"id","time","first","last","pictures","port","kind","hex","more","frames":
 *   [["0000.jpg",seconds],..]}, and events.json: all events without their frames, and the conditions
 *   "rules":[{"line","fixed" (by an option),"met","value" (the last one)},..]. Everyone can read them (for the web page).
 * The monitors write their recording once a second: a problem is seen up to about 2 s late, its pictures are still in RAM. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <regex.h>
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
#define HELD  16
#define LINE  256
#define KIND  240
#define HART_LATE 4                                     /* s: a request of 1200 bps alone can take 2.5 s */
struct hart { char op, addr[12]; int cmd, n, nst; uint8_t st[2], d[256]; char body[1100]; };     /* op: q request, r response, b burst, 0: none; body: hex without preamble and check byte */
struct state { char key[20]; int known, was; uint32_t bits; uint16_t w[4]; };
struct pic  { double t; size_t n, cap; uint8_t * p; };
struct port { char name[64]; long sec; off_t pos; char id[64]; double t; char kind[32], hex[2100], tail[17]; int fc, slave, start, count; char req[17], wr[17]; int hart; struct hart hq; double baud; };     /* baud: 0: not known; t: a request without an answer yet, 0: none; fc ..: the read request just before, 0: none; hq: that of a HART port */
struct rule { char line[LINE], name[64], port[64], text[48], cond[64]; int ir, slave, start, n, swap, known, was; char fmt, op; double v, to; uint32_t bits; uint16_t w[4]; unsigned met;
              char area, addr[12], pre[40]; int cmd, len; struct state st[HELD]; unsigned nexts; };     /* HART: area S D Q or 0, cmd -1: every one, start: the byte, len: bytes */
struct pat  { char line[LINE], name[64], port[64], text[160]; regex_t re; char held[HELD][80]; unsigned next, met; };     /* held: port and request whose response matches */
static struct pic  ring[SLOTS];
static unsigned    head;                                /* pictures so far: the newest is ring[(head - 1) % SLOTS] */
static struct port ports[PORTS];
static int         nports;
static struct rule rules[RULES];
static int         nrules;
static struct pat  pats[RULES];
static int         npats;
static int         frules, fpats;                      /* the first ones are options, the others of the file */
static const char * conds = "/etc/ekit/camera.rules";
static char        types[64];                          /* the T line of the file */
static int         opt_crc = 1, opt_exc = 1, opt_ans = 1;
static const char * rec = "/run/ekit/rec", * out = "/run/ekit-cam";
static double      before = 5, after = 5, idle = 30, fps = 15, late = 1, slow;      /* slow: s of the longest request on the slowest port */
static long        maxmb = 300;
static int         on_crc = 1, on_exc = 1, on_ans = 1;
static volatile sig_atomic_t quit;
static struct { int on, more; double t; char port[64], kind[KIND], hex[2100]; } ev;
static double      ended;                               /* the end of the last event */
static unsigned    joined, skipped, silent;
static int         harts;                               /* there is a HART port */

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

/* s from the start of the request p->t to the latest start of its answer: the time it takes on the line counts too, 11 bits a byte */
static double limit(const struct port * p)
{
    if(p->hart) { return late > HART_LATE ? late : HART_LATE; }
    return late + (p->baud > 0 ? strlen(p->hex) / 2 * 11 / p->baud : 0);
}

static void unanswered(struct port * p)
{
    char kind[48]; snprintf(kind, sizeof kind, "no answer %.4s", p->kind + 9);    /* "request  FC03", "write    FC06" */
    if(p->hart) { snprintf(kind, sizeof kind, "HART no answer CMD %d", p->hq.cmd); }
    double t = p->t; p->t = 0; silent++; problem(p->name, kind, p->hex, t);
}

/* a frame of the port: is it the answer to the request before it? */
static void answer(struct port * p, const char * kind, const char * hex, double t)
{
    int req = !strncmp(kind, "request", 7) || !strncmp(kind, "write", 5), ans = !strncmp(kind, "response", 8) || !strncmp(kind, "exception", 9);
    if(p->t > 0 && (req || (ans && !strncmp(hex, p->hex, 2) && t - p->t > limit(p)))) { unanswered(p); }
    p->t = 0;
    /* a write joined with the frame before it is a CRC error to the monitor, and the echo of FC06 then the write: no answer is due to it */
    int echo = req && p->tail[0] && !strcmp(hex, p->tail);
    size_t n = strlen(hex); snprintf(p->tail, sizeof p->tail, "%s", !strncmp(kind, "CRC", 3) && n > 16 ? hex + n - 16 : "");
    if(req && !echo && strncmp(hex, "00", 2)) { p->t = t; snprintf(p->kind, sizeof p->kind, "%s", kind); snprintf(p->hex, sizeof p->hex, "%s", hex); }
}

/* of a HART rule: [A3:]C200[/01FF]:D4 */
static int place(struct rule * r, const char * c)
{
    char * e; size_t n; int x = 0;
    if(toupper((unsigned char)*c) == 'A')
    {
        n = strspn(++c, "0123456789ABCDEFabcdef"); if(c[n] != ':') { return 0; }
        if(n == 10) { for(size_t i = 0; i < n; i++) { r->addr[i] = toupper((unsigned char)c[i]); } if(r->addr[0] > '3') { return 0; } }     /* without the bits of the master and the burst mode */
        else { long a = strtol(c, &e, 10); if(!n || e != c + n || a > 63) { return 0; } snprintf(r->addr, sizeof r->addr, "%d", (int)(a & 63)); }
        c += n + 1;
    }
    if(toupper((unsigned char)*c++) != 'C') { return 0; }
    if(*c == '*') { r->cmd = -1; c++; }
    else { if(!isdigit((unsigned char)*c)) { return 0; } long v = strtol(c, &e, 10); if(v > 255) { return 0; } r->cmd = v; c = e; }
    if(*c == '/')
    {
        n = strspn(++c, "0123456789ABCDEFabcdef"); if(!n || n & 1 || n >= sizeof r->pre) { return 0; }
        for(size_t i = 0; i < n; i++) { r->pre[i] = toupper((unsigned char)c[i]); } c += n;
    }
    if(*c++ != ':') { return 0; }
    r->area = toupper((unsigned char)*c++); if(!r->area || !strchr("SDQ", r->area)) { return 0; }
    return sscanf(c, "%3d%n", &r->start, &x) == 1 && isdigit((unsigned char)*c) && !c[x];
}

/* PORT,HR:S1:100[,FORMAT[,swap|swap2]],CONDITION; 0: not understood */
static int rule(const char * arg)
{
    char b[LINE], * save = 0, * f[6], * e; int n = 0, k = 0; if(nrules == RULES || strlen(arg) >= sizeof b) { return 0; }
    struct rule * r = &rules[nrules]; memset(r, 0, sizeof *r); r->fmt = 'W'; r->n = 1; snprintf(b, sizeof b, "%s", arg);
    for(char * t = strtok_r(b, ",", &save); t; t = strtok_r(0, ",", &save)) { if(n == 5) { return 0; } f[n++] = t; }
    int hart = n > 1 && !strncasecmp(f[1], "HART:", 5);
    if(n < 3 || strlen(f[0]) >= sizeof r->port || strlen(f[1]) >= sizeof r->text || strlen(f[n - 1]) >= sizeof r->cond) { return 0; }
    strcpy(r->port, f[0]); strcpy(r->text, f[1]); strcpy(r->cond, f[n - 1]);
    long a = 0;
    if(hart) { if(!place(r, f[1] + 5)) { return 0; } r->fmt = 'B'; r->len = 1; }
    else {
    char kind[3]; if(sscanf(f[1], "%2[HIRhir]:%*1[Ss]%3d:%n", kind, &r->slave, &k) != 2 || !k || !isdigit((unsigned char)f[1][k])) { return 0; }
    r->ir = !strcasecmp(kind, "IR"); if(!r->ir && strcasecmp(kind, "HR")) { return 0; }
    a = strtol(f[1] + k, &e, strncasecmp(f[1] + k, "0x", 2) ? 10 : 16); if(*e || a > 0xFFFF || r->slave < 1 || r->slave > 255) { return 0; }
    }
    if(n > 3)
    {
        r->fmt = f[2][0]; if(f[2][1] || !strchr(hart ? "BCWSDIFQJVbcwsdifqjv" : "WSDIFQJVwsdifqjv", r->fmt)) { return 0; }
        if(strchr("bc", r->fmt)) { r->fmt = toupper((unsigned char)r->fmt); }
        r->n = strchr("BCWSws", r->fmt) ? 1 : strchr("DIFdif", r->fmt) ? 2 : 4; r->len = strchr("BC", r->fmt) ? 1 : 2 * r->n;
    }
    if(n > 4) { r->swap = !strcmp(f[3], "swap") ? 1 : !strcmp(f[3], "swap2") ? 2 : 0; if(!r->swap) { return 0; } }
    if(hart) { if(r->start + r->len > (r->area == 'S' ? 2 : 255)) { return 0; } } else { r->start = a; if(a + r->n > 0x10000) { return 0; } }
    const char * c = r->cond; if(!strcmp(c, "change")) { r->op = 'c'; nrules++; return 1; }
    const char * dots = strstr(c, "..");
    if(dots && dots != c)
    {
        r->op = 'o'; r->v = strtod(c, &e); if(e == dots + 1) { e--; }                /* "1..5": strtod takes "1." */
        if(isspace((unsigned char)*c) || e != dots || !dots[2] || isspace((unsigned char)dots[2])) { return 0; }
        r->to = strtod(dots + 2, &e); if(*e || !(r->v <= r->to)) { return 0; }
        nrules++; return 1;
    }
    r->op = c[0]; if(!c[0] || !strchr("<>=!&", c[0])) { return 0; }
    if(c[1] == '=') { r->op = c[0] == '>' ? 'g' : c[0] == '<' ? 'l' : c[0]; c += 2; } else if(c[0] == '!' || c[0] == '=') { return 0; } else { c++; }
    r->v = strtod(c, &e); if(!*c || isspace((unsigned char)*c) || *e || r->v != r->v) { return 0; }
    if(r->op == '&' && (!strchr("BCWSDIwsdi", r->fmt) || r->v < 1 || r->v > 0xFFFFFFFFu || r->v != (double)(uint32_t)r->v)) { return 0; }
    nrules++; return 1;
}

static double value(const struct rule * r)
{
    uint16_t w[4]; uint64_t x = 0; uint32_t y; float f; double d; int n = r->n;
    for(int i = 0; i < n; i++) { w[i] = n == 1 ? r->w[i] : r->swap == 1 ? r->w[n - 1 - i] : r->swap == 2 ? r->w[i ^ 1] : r->w[i]; }
    for(int i = 0; i < n; i++) { uint16_t z = islower((unsigned char)r->fmt) ? (uint16_t)(w[n - 1 - i] << 8 | w[n - 1 - i] >> 8) : w[i]; x = x << 16 | z; }
    switch(toupper((unsigned char)r->fmt))
    {
    case 'C': return (int8_t)x;
    case 'S': return (int16_t)x;  case 'I': return (int32_t)x;  case 'J': return (double)(int64_t)x;
    case 'F': y = (uint32_t)x; memcpy(&f, &y, 4); return f;     case 'V': memcpy(&d, &x, 8); return d;
    }
    return (double)x;
}

static int      digits(const struct rule * r) { return r->len == 1 ? 2 : 4 * r->n; }
static uint32_t flags(const struct rule * r) { return (uint32_t)(int64_t)value(r) & (r->len == 1 ? 0xFF : r->n == 1 ? 0xFFFF : 0xFFFFFFFF); }

/* a new value of a rule: does it start to meet the condition? */
static void judge(struct port * p, struct rule * r, const uint16_t * w, const char * frame, double t)
{
    int chg = memcmp(w, r->w, sizeof r->w) != 0, is = 0; memcpy(r->w, w, sizeof r->w); double v = value(r);
    switch(r->op)
    {
    case '>': is = v > r->v; break;   case 'g': is = v >= r->v; break;  case '<': is = v < r->v; break;  case 'l': is = v <= r->v; break;
    case '=': is = v == r->v; break;  case '!': is = v != r->v; break;  case 'c': is = chg; break;  case 'o': is = !(v >= r->v && v <= r->to); break;
    }
    if(r->op == '&')                                     /* every bit that goes on, also while others are on */
    {
        uint32_t b = flags(r), on = b & (uint32_t)r->v, up = on & ~r->bits; r->bits = on; r->known = 1;
        if(up) { char kind[KIND]; snprintf(kind, sizeof kind, "%s%s%s = 0x%0*X (%s)", r->name, r->name[0] ? ": " : "", r->text, digits(r), b, r->cond); r->met++; problem(p->name, kind, frame, t); }
        return;
    }
    if(r->known && is && (!r->was || r->op == 'c'))
    {
        char kind[KIND]; snprintf(kind, sizeof kind, "%s%s%s = %.*g (%s)", r->name, r->name[0] ? ": " : "", r->text, toupper((unsigned char)r->fmt) == 'F' ? 7 : 15, v, r->cond);
        r->met++; problem(p->name, kind, frame, t);
    }
    r->known = 1; r->was = is;
}

/* count registers from start on, hex: 4 digits each, read or written; slave 0: written to all of them */
static void registers(struct port * p, int ir, int slave, int start, int count, const char * hex, const char * frame, double t)
{
    for(int k = 0; k < nrules; k++)
    {
        struct rule * r = &rules[k]; uint16_t w[4] = { 0 };
        if(r->area || r->ir != ir || (slave && r->slave != slave) || r->start < start || r->start + r->n > start + count || strcmp(r->port, p->name)) { continue; }
        for(int i = 0; i < r->n; i++) { unsigned v = 0; sscanf(hex + 4 * (r->start - start + i), "%4x", &v); w[i] = v; }
        judge(p, r, w, frame, t);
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

/* PORT,REGEX; 0: not understood. Not one that matches nothing at all: it would match every frame */
static int pattern(const char * arg)
{
    const char * c = strchr(arg, ','); if(npats == RULES || !c || c == arg) { return 0; }
    struct pat * q = &pats[npats]; memset(q, 0, sizeof *q); size_t n = strlen(++c);
    if((size_t)(c - arg) > sizeof q->port || !n || n >= sizeof q->text) { return 0; }
    for(size_t i = 0; i < n; i++) { if(c[i] <= ' ' || c[i] > '~' || c[i] == '"' || c[i] == '\\') { return 0; } }     /* it is written to event.json as it is */
    memcpy(q->port, arg, c - arg - 1); memcpy(q->text, c, n);
    if(regcomp(&q->re, c, REG_EXTENDED | REG_ICASE)) { return 0; }
    if(!regexec(&q->re, "", 0, 0, 0)) { regfree(&q->re); return 0; }
    npats++; return 1;
}

/* the frame h has a match that starts at a whole byte */
static int match(const regex_t * re, const char * h)
{
    regmatch_t m; int i = 0;
    while(!regexec(re, h + i, 1, &m, i ? REG_NOTBOL : 0)) { i += m.rm_so; if(!(i & 1)) { return 1; } if(!h[i]) { break; } i++; }
    return 0;
}

/* "R RULE [NAME]", "P PORT,REGEX [NAME]", "T .."; 0: not understood */
static int condition(const char * l)
{
    char spec[LINE]; size_t n = strcspn(l + (l[0] ? 1 : 0), "\n"); const char * name = "";
    if(!l[0] || l[1] != ' ' || n + 1 >= LINE) { return 0; }
    for(const char * c = l; *c; c++) { if((unsigned char)*c < ' ' || *c == 127 || *c == '"' || *c == '\\') { return 0; } }
    snprintf(spec, sizeof spec, "%s", l + 2); char * b = strchr(spec, ' '); if(b) { *b = 0; name = b + 1; }
    if(strlen(name) >= 64 || (b && !*name)) { return 0; }
    size_t k = 2 + strlen(spec);                         /* the same one with another name is the same */
    for(int i = 0; i < nrules; i++) { if(!strncmp(rules[i].line, l, k) && (!rules[i].line[k] || rules[i].line[k] == ' ')) { return 0; } }
    for(int i = 0; i < npats; i++)  { if(!strncmp(pats[i].line, l, k)  && (!pats[i].line[k]  || pats[i].line[k] == ' '))  { return 0; } }
    if(l[0] == 'R' && rule(spec))    { strcpy(rules[nrules - 1].line, l); strcpy(rules[nrules - 1].name, name); return 1; }
    if(l[0] == 'P' && pattern(spec)) { strcpy(pats[npats - 1].line, l);   strcpy(pats[npats - 1].name, name);   return 1; }
    if(l[0] == 'T' && !b && !types[0] && strlen(spec) < sizeof types)
    {
        char w[64], * save = 0; snprintf(w, sizeof w, "%s", spec);
        for(char * t = strtok_r(w, ",", &save); t; t = strtok_r(0, ",", &save)) { if(strcmp(t, "crc") && strcmp(t, "exception") && strcmp(t, "noanswer") && strcmp(t, "none")) { return 0; } }
        strcpy(types, spec); return spec[0] != 0;
    }
    return 0;
}

static void settypes(const char * t, int * c, int * e, int * a) { *c = !!strstr(t, "crc"); *e = !!strstr(t, "exception"); *a = !!strstr(t, "noanswer"); }

/* the file with conditions, when it is another one than before; what stays keeps its state. 1: it was read */
static int conditions(void)
{
    static struct stat was; struct stat s; static struct rule old[RULES]; static struct pat olp[RULES]; int n = nrules, m = npats; char l[LINE + 2];
    if(stat(conds, &s)) { memset(&s, 0, sizeof s); }
    if(s.st_ino == was.st_ino && s.st_size == was.st_size && s.st_mtim.tv_sec == was.st_mtim.tv_sec && s.st_mtim.tv_nsec == was.st_mtim.tv_nsec) { return 0; }
    was = s; memcpy(old, rules, sizeof old); memcpy(olp, pats, sizeof olp); nrules = frules; npats = fpats; types[0] = 0;
    FILE * f = s.st_ino ? fopen(conds, "r") : 0;
    while(f && fgets(l, sizeof l, f))
    {
        size_t k = strlen(l); if(k && l[k - 1] == '\n') { l[--k] = 0; } else if(k == sizeof l - 1) { for(int c; (c = getc(f)) != EOF && c != '\n'; ) { } }
        if(!k || l[0] == '#') { continue; }
        if(!condition(l)) { fprintf(stderr, "ekit-cam: %s: not understood, twice, or more than %d: %s\n", conds, RULES, l); continue; }
        for(int i = frules; l[0] == 'R' && i < n; i++)
        {
            struct rule * r = &rules[nrules - 1]; if(strcmp(old[i].line, l)) { continue; }
            r->known = old[i].known; r->was = old[i].was; r->bits = old[i].bits; r->met = old[i].met; memcpy(r->w, old[i].w, sizeof r->w); memcpy(r->st, old[i].st, sizeof r->st); r->nexts = old[i].nexts;
        }
        for(int i = fpats; l[0] == 'P' && i < m; i++)
        {
            struct pat * q = &pats[npats - 1]; if(strcmp(olp[i].line, l)) { continue; }
            memcpy(q->held, olp[i].held, sizeof q->held); q->next = olp[i].next; q->met = olp[i].met;
        }
    }
    if(f) { fclose(f); }
    for(int i = fpats; i < m; i++) { regfree(&olp[i].re); }
    on_crc = opt_crc; on_exc = opt_exc; on_ans = opt_ans; if(types[0]) { settypes(types, &on_crc, &on_exc, &on_ans); }
    if(!on_ans) { for(int i = 0; i < nports; i++) { ports[i].t = 0; } }
    return 1;
}

/* -C FILE: for the setting program of the web page; a frame of the longest kind is tried too */
static int check(const char * file)
{
    static char l[LINE + 2], h[513]; FILE * f = fopen(file, "r"); if(!f) { perror(file); return 1; } memset(h, '5', 512);
    while(fgets(l, sizeof l, f))
    {
        l[strcspn(l, "\n")] = 0; if(!l[0] || l[0] == '#') { continue; }
        if(!condition(l)) { printf("%s: %s\n", nrules == RULES || npats == RULES ? "too many conditions" : "not understood, or there already", l); return 2; }
        if(l[0] == 'P') { match(&pats[npats - 1].re, h); }
    }
    fclose(f); return 0;
}

/* a good frame of a HART port (kind: "HART request" ..); 0: it is none */
static int frame(struct hart * h, const char * kind, const char * hex)
{
    uint8_t b[300]; int n = 0, at; memset(h, 0, sizeof *h);
    char op = !strcmp(kind, "HART request") ? 'q' : !strcmp(kind, "HART response") ? 'r' : !strcmp(kind, "HART burst") ? 'b' : 0; if(!op) { return 0; }
    while(!strncasecmp(hex, "FF", 2)) { hex += 2; }
    for(unsigned v; n < (int)sizeof b && hex[2 * n] && hex[2 * n + 1] && sscanf(hex + 2 * n, "%2x", &v) == 1; n++) { b[n] = v; }
    at = 1 + (n && b[0] & 0x80 ? 5 : 1) + (n ? b[0] >> 5 & 3 : 0);                   /* delimiter, address, expansion */
    if(n < at + 3 || n != at + 2 + b[at + 1] + 1) { return 0; }
    if(b[0] & 0x80) { snprintf(h->addr, sizeof h->addr, "%02X%02X%02X%02X%02X", b[1] & 0x3F, b[2], b[3], b[4], b[5]); } else { snprintf(h->addr, sizeof h->addr, "%d", b[1] & 0x3F); }
    h->cmd = b[at]; h->n = b[at + 1]; at += 2;
    if(op != 'q') { h->nst = h->n < 2 ? 0 : 2; memcpy(h->st, b + at, h->nst); at += h->nst; h->n -= h->nst; }
    memcpy(h->d, b + at, h->n); snprintf(h->body, sizeof h->body, "%.*s", 2 * (n - 1), hex); h->op = op;
    return 1;
}

static int hart_of(const struct hart * a, const struct hart * b) { return a->op == 'q' && a->cmd == b->cmd && !strcmp(a->addr, b->addr); }     /* b: an answer to a */

/* the bytes of a HART frame that the rules look at; each device and command has its own state, the second status byte (of the device) one for all commands */
static void hart_values(struct port * p, const struct hart * h, const char * hex, double t)
{
    for(int k = 0; k < nrules; k++)
    {
        struct rule * r = &rules[k]; const struct hart * q = h->op == 'q' ? h : hart_of(&p->hq, h) && h->op == 'r' ? &p->hq : 0; uint16_t w[4] = { 0 }; char key[20];
        if(!r->area || strcmp(r->port, p->name) || (r->area == 'Q') != (h->op == 'q') || (r->addr[0] && strcmp(r->addr, h->addr)) || (r->cmd >= 0 && r->cmd != h->cmd)) { continue; }
        const uint8_t * b = r->area == 'S' ? h->st : h->d; if(r->start + r->len > (r->area == 'S' ? h->nst : h->n)) { continue; }
        int pre = strlen(r->pre) / 2, same = 1;
        if(pre) { if(!q || q->n < pre) { continue; } for(int i = 0; i < pre; i++) { char x[3]; snprintf(x, sizeof x, "%02X", q->d[i]); same &= !strncmp(x, r->pre + 2 * i, 2); } if(!same) { continue; } }
        b += r->start; if(r->len == 1) { w[0] = b[0]; } else { for(int i = 0; i < r->n; i++) { w[i] = b[2 * i] << 8 | b[2 * i + 1]; } }
        if(r->area == 'S' && r->start == 1) { snprintf(key, sizeof key, "%s", h->addr); } else { snprintf(key, sizeof key, "%s %d", h->addr, h->cmd); }
        struct state * s = 0; for(int i = 0; i < HELD && !s; i++) { if(!r->st[i].key[0] || !strcmp(r->st[i].key, key)) { s = &r->st[i]; } }
        if(!s) { s = &r->st[r->nexts++ % HELD]; memset(s, 0, sizeof *s); }
        strcpy(s->key, key); r->known = s->known; r->was = s->was; r->bits = s->bits; memcpy(r->w, s->w, sizeof r->w);
        judge(p, r, w, hex, t);
        s->known = r->known; s->was = r->was; s->bits = r->bits; memcpy(s->w, r->w, sizeof s->w);
    }
}

/* the patterns on a HART frame; a response counts once until the response to the same request does not match any more. 1: a problem */
static int hart_patterns(struct port * p, const struct hart * h, const char * hex, double t)
{
    int hit = 0, known = h->op == 'r' && hart_of(&p->hq, h); uint32_t sum = 5381; char key[80];
    if(known) { for(int i = 0; i < p->hq.n; i++) { sum = sum * 33 ^ p->hq.d[i]; } }
    size_t m = snprintf(key, sizeof key, "%.40s %s %d%c", p->name, h->addr, h->cmd, h->op); if(known) { snprintf(key + m, sizeof key - m, " %08X", sum); }
    for(int k = 0; k < npats; k++)
    {
        struct pat * q = &pats[k]; int at = -1, same = 0; if(strcmp(q->port, "*") && strcmp(q->port, p->name)) { continue; }
        int is = match(&q->re, h->body);
        if(h->op != 'q')
        {
            for(int i = 0; i < HELD; i++) { if(!strncmp(q->held[i], key, m)) { same = 1; if((known || h->op == 'b') && !strcmp(q->held[i], key)) { at = i; } } }
            if(!is) { if(at >= 0) { q->held[at][0] = 0; } continue; }
            if(known || h->op == 'b' ? at >= 0 : same) { continue; }
            if(known || h->op == 'b') { int i = 0; while(i < HELD && q->held[i][0]) { i++; } if(i == HELD) { i = q->next++ % HELD; } memcpy(q->held[i], key, sizeof key); }
        }
        if(is) { char kind[KIND]; snprintf(kind, sizeof kind, "%s%spattern %.90s", q->name, q->name[0] ? ": " : "", q->text); q->met++; hit = 1; problem(p->name, kind, hex, t); }
    }
    return hit;
}

/* a frame of a HART port */
static void hart_line(struct port * p, const char * kind, const char * hex, double t)
{
    static struct hart h; int good = frame(&h, kind, hex), noise = !good && !strcmp(kind, "HART noise"); p->hart = harts = 1;
    if(noise) { return; }                                /* a modem can give a wrong byte where the carrier starts */
    if(on_ans && h.op != 'b')
    {
        if(p->t > 0 && (h.op == 'q' || (h.op == 'r' && !strcmp(h.addr, p->hq.addr) && t - p->t > limit(p)))) { unanswered(p); }
        p->t = 0; if(h.op == 'q') { p->t = t; snprintf(p->kind, sizeof p->kind, "%s", kind); snprintf(p->hex, sizeof p->hex, "%s", hex); }
    }
    if(good) { hart_values(p, &h, hex, t); hart_patterns(p, &h, hex, t); } else if(on_crc) { problem(p->name, kind, hex, t); }
    if(h.op != 'b') { p->hq = h; if(h.op != 'q') { p->hq.op = 0; } }      /* only the request just before */
}

/* a whole frame, n digits with its CRC; 1: a problem */
static int bytes(struct port * p, const char * h, int n, double t)
{
    static char body[2100]; unsigned s, fc; int hit = 0; if(n < 8 || sscanf(h, "%2x%2x", &s, &fc) != 2) { return 0; }
    int rd = fc == 3 || fc == 4, resp = rd && n != 16;   /* a response has an odd number of bytes, a request 8 */
    int echo = fc == 6 && n == 16 && !strncmp(h, p->wr, 16); snprintf(p->wr, sizeof p->wr, "%.*s", fc == 6 && n == 16 && !echo ? 16 : 0, h);
    int known = resp && p->req[0] && !strncmp(h, p->req, 4);
    snprintf(body, sizeof body, "%.*s", n - 4, h);
    for(int k = 0; k < npats && !echo; k++)
    {
        struct pat * q = &pats[k]; char key[80]; int at = -1, same = 0; if(strcmp(q->port, "*") && strcmp(q->port, p->name)) { continue; }
        int is = match(&q->re, body);
        if(resp)
        {
            size_t m = snprintf(key, sizeof key, "%s %.4s", p->name, h); if(known) { snprintf(key + m - 4, sizeof key - m + 4, "%.16s", p->req); }
            for(int i = 0; i < HELD; i++) { if(!strncmp(q->held[i], key, m)) { same = 1; if(known && !strcmp(q->held[i], key)) { at = i; } } }
            if(!is) { if(at >= 0) { q->held[at][0] = 0; } continue; }
            if(known ? at >= 0 : same) { continue; }     /* request not known (a damaged frame before it): most likely the same one */
            if(known) { int i = 0; while(i < HELD && q->held[i][0]) { i++; } if(i == HELD) { i = q->next++ % HELD; } memcpy(q->held[i], key, sizeof key); }
        }
        if(is) { char kind[KIND]; snprintf(kind, sizeof kind, "%s%spattern %.90s", q->name, q->name[0] ? ": " : "", q->text); q->met++; hit = 1; problem(p->name, kind, h, t); }
    }
    snprintf(p->req, sizeof p->req, "%.*s", rd && !resp ? 16 : 0, h);
    return hit;
}

/* a frame of the recording; one that is two or more whole frames joined: each of them */
static int patterns(struct port * p, const char * kind, const char * hex, double t)
{
    int n = strlen(hex) / 2, hit = 0, from = 0; static uint8_t b[1050]; static char one[2100];
    if(strncmp(kind, "CRC", 3)) { return !strcmp(kind, "short") ? 0 : bytes(p, hex, 2 * n, t); }
    for(int i = 0; i < n; i++) { unsigned v = 0; sscanf(hex + 2 * i, "%2x", &v); b[i] = v; }
    if(!whole(b, n)) { p->req[0] = p->wr[0] = 0; return 0; }
    for(int to = 4; to <= n; to++)
    {
        if(to - from < 4 || !whole(b + from, to - from) || (to < n && !whole(b + to, n - to))) { continue; }
        snprintf(one, sizeof one, "%.*s", 2 * (to - from), hex + 2 * from); hit |= bytes(p, one, 2 * (to - from), t); from = to;
    }
    return hit;
}

/* no frame at all after a request: the recording is written once a second and a frame when it has ended (256 bytes at 1200: 2.4 s), so 4 s
 * more. Only while the monitor runs: it writes DIR/../PORT.json every second. */
#define QUIET 4
static void quiet(struct port * p)
{
    char path[512]; struct stat s; double t = now(CLOCK_REALTIME);
    if(p->t <= 0 || t < p->t + limit(p) + QUIET) { return; }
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
        char id[64]; snprintf(id, sizeof id, "%.63s", l); if(p->id[0] && strcmp(id, p->id)) { p->t = 0; p->fc = 0; p->req[0] = p->wr[0] = 0; p->hq.op = 0; }
        memcpy(p->id, id, sizeof id);
        const char * s = strstr(l, "\"setting\":\""); p->baud = s ? atof(s + 11) : 0;      /* not there: a monitor from before 1.00.50 */
        if(p->baud > 0 && 256 * 11 / p->baud > slow) { slow = 256 * 11 / p->baud; }
        return;
    }
    if(sscanf(l, "[%*d,\"%*[^\"]\",\"%31[^\"]\",\"%2099[0-9A-Fa-f]\",%lf]", kind, hex, &t) != 3) { return; }
    if(!strncmp(kind, "HART ", 5)) { hart_line(p, kind, hex, t); return; }
    if(p->hart) { p->hart = 0; p->t = 0; }               /* the port was changed to MODBUS */
    if(on_ans) { answer(p, kind, hex, t); }
    if(nrules) { values(p, kind, hex, t); }
    if(npats && patterns(p, kind, hex, t)) { return; }   /* an exception that matches is one problem, not two */
    int crc = !strncmp(kind, "CRC", 3), exc = !strncmp(kind, "exception", 9);
    if(!(crc && on_crc) && !(exc && on_exc)) { return; }
    if(crc)
    {
        for(unsigned v; hex[2 * n] && hex[2 * n + 1] && sscanf(hex + 2 * n, "%2x", &v) == 1; n++) { b[n] = v; }
        if(whole(b, n)) { joined++; return; }
    }
    problem(p->name, kind, hex, t);
}

/* the file that is there at the start: only what its monitors say of themselves (the speed) */
static void heads(struct port * p, const char * path)
{
    FILE * f = fopen(path, "r"); char * l = 0; size_t cap = 0; off_t at = 0; if(!f) { return; }
    for(ssize_t n; at < p->pos && (n = getline(&l, &cap, f)) > 0; at += n) { if(l[0] == '{') { line(p, l); } }
    free(l); fclose(f);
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
            p->pos = stat(path, &s) ? 0 : s.st_size; heads(p, path);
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
    fprintf(o, "{\"version\":1,\"types\":\"%s%s%s\",\"rules\":[", on_crc ? "crc," : "", on_exc ? "exception," : "", on_ans ? "noanswer," : ""); int some = 0;
    for(int i = 0; i < nrules; i++)
    {
        struct rule * r = &rules[i]; char v[40] = "";
        if(r->known && r->op == '&') { snprintf(v, sizeof v, "0x%0*X", digits(r), flags(r)); } else if(r->known) { snprintf(v, sizeof v, "%.*g", toupper((unsigned char)r->fmt) == 'F' ? 7 : 15, value(r)); }
        fprintf(o, "%s\n{\"line\":\"%s\",\"fixed\":%d,\"met\":%u,\"value\":\"%s\"}", some ? "," : "", r->line, i < frules, r->met, v); some = 1;
    }
    for(int i = 0; i < npats; i++) { fprintf(o, "%s\n{\"line\":\"%s\",\"fixed\":%d,\"met\":%u}", some ? "," : "", pats[i].line, i < fpats, pats[i].met); some = 1; }
    fprintf(o, "],\n\"events\":["); some = 0;
    for(int i = 0; i < n; i++)
    {
        snprintf(done, sizeof done, "%s/%.14s/event.json", out, id[i]); FILE * f = fopen(done, "r"); if(!f) { continue; }
        char * e = fgets(l, sizeof l, f) ? strstr(l, ",\"frames\":[") : 0; fclose(f); if(!e) { continue; }
        *e = 0; fprintf(o, "%s\n%s}", some ? "," : "", l); some = 1;
    }
    fprintf(o, "\n]}\n"); snprintf(done, sizeof done, "%s/events.json", out);
    if(fclose(o) || rename(path, done)) { perror(done); }
}

/* a number that changes with the values and the counts of the conditions */
static uint32_t state(void)
{
    uint32_t h = nrules * 64 + npats;
    for(int i = 0; i < nrules; i++) { h = h * 31 + rules[i].met; h = h * 31 + rules[i].known; for(int k = 0; k < 4; k++) { h = h * 31 + rules[i].w[k]; } }
    for(int i = 0; i < npats; i++) { h = h * 31 + pats[i].met; }
    return h;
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
    const char * dev = "/dev/video0"; int w = 1280, h = 720, o, count = 0, events = 0, k; char l[LINE];
    while((o = getopt(argc, argv, "d:s:f:b:a:i:m:t:w:R:P:c:C:r:o:n:")) != -1) switch(o)
    {
    case 'd': dev = optarg; break;            case 's': if(sscanf(optarg, "%dx%d", &w, &h) != 2) { goto usage; } break;
    case 'f': fps = atof(optarg); break;      case 'b': before = atof(optarg); break;   case 'a': after = atof(optarg); break;
    case 'i': idle = atof(optarg); break;     case 'm': maxmb = atol(optarg); break;    case 'n': count = atoi(optarg); break;
    case 't': settypes(optarg, &opt_crc, &opt_exc, &opt_ans); break;
    case 'c': conds = optarg; break;          case 'C': return check(optarg);
    case 'w': late = atof(optarg); break;
    case 'R': snprintf(l, sizeof l, "R %s", optarg); if(!condition(l)) { fprintf(stderr, "ekit-cam: -R %s: PORT,HR:S1:100[,FORMAT[,swap|swap2]],CONDITION or PORT,HART:C3:D0,.. (%d at most)\n", optarg, RULES); return 2; } break;
    case 'P': snprintf(l, sizeof l, "P %s", optarg); if(!condition(l)) { fprintf(stderr, "ekit-cam: -P %s: PORT,REGEX: an extended regular expression without blanks, \\ and quotes, not one that matches everything (%d at most)\n", optarg, RULES); return 2; } break;
    case 'r': rec = optarg; break;            case 'o': out = optarg; break;
    default: usage: fprintf(stderr, "usage: see the top of ekit-cam.c\n"); return 2;
    }
    frules = nrules; fpats = npats; on_crc = opt_crc; on_exc = opt_exc; on_ans = opt_ans; conditions();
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
    room(0); list(); scan(1); double look = now(CLOCK_MONOTONIC), told = look, next = 0; uint32_t st = state(); unsigned bad = 0, seen = 0;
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
                if(e->t > c->t - before - after - (harts && late < HART_LATE ? HART_LATE : late) - slow - 5) { break; }
                struct pic * n = &ring[head % SLOTS]; if(!n->p) { n->p = e->p; n->cap = e->cap; } else { free(e->p); } e->p = 0; e->cap = e->n = 0; e->t = 0;
            }
        }
        if(ioctl(fd, VIDIOC_QBUF, &b)) { die("buffer"); }
        if(now(CLOCK_MONOTONIC) - look >= 0.25) { look = now(CLOCK_MONOTONIC); int c = conditions(); scan(0); if(c || (look - told >= 2 && state() != st)) { told = look; st = state(); list(); } }
        if(ev.on && head && ring[(head - 1) % SLOTS].t > ev.t + after + 1.5)    /* 1.5 s: the problems of the last second are in the recording */
        {
            if(save()) { events++; } ended = ev.t + after; ev.on = 0;
            if(count && events >= count) { break; }
        }
    }
    if(ev.on && save()) { events++; }                   /* stopped before its end: what there is */
    printf("pictures %u, bad %u, events %d, joined frames left out %u, problems too soon after an event %u, requests without an answer %u\n", seen, bad, events, joined, skipped, silent);
    for(int i = 0; i < nrules; i++) { printf("%s %s %c %s: met %u times%s\n", rules[i].port, rules[i].text, rules[i].fmt, rules[i].cond, rules[i].met, rules[i].known ? "" : ", never seen"); }
    for(int i = 0; i < npats; i++) { printf("%s %s: met %u times\n", pats[i].port, pats[i].text, pats[i].met); }
    k = f.type; ioctl(fd, VIDIOC_STREAMOFF, &k);
    return 0;
}
