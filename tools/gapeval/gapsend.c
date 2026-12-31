/*
 * gapsend: packets with exact gaps for the GAP timer evaluation of ekit (#7)
 *
 *   gapsend PORT BAUD GAP_MS MODE REPEAT SEED [wire [LEN [LEN2]]] > send.csv
 *     MODE inter: 4 byte packets written at once; the gap before each packet is GAP_MS x
 *                 {0.25 0.5 0.75 0.9 1.0 1.1 1.25 1.5 2 3} (REPEAT times each, shuffled)
 *     MODE intra: the 4 bytes of a packet one by one, I = GAP_MS x {0.25 0.5 0.75 0.9} between them,
 *                 3 x GAP_MS between packets (a GAP inside a packet is a wrong split)
 *   packet k: A5 k_hi k_lo 5A (LEN bytes: A5 k_hi k_lo 33 .. 5A; LEN2: the odd packets, #26)
 *   csv: k,mult,intended_us,actual_us,t_end_us (t_end_us: CLOCK_REALTIME at the end of the write)
 * busy wait on the monotonic clock (QueryPerformanceCounter on Windows)
 */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifdef _WIN32
#include <windows.h>
static HANDLE h;
static LARGE_INTEGER freq;
static int64_t now_us(void) { LARGE_INTEGER c; QueryPerformanceCounter(&c); return (int64_t)(c.QuadPart * 1000000.0 / freq.QuadPart); }
static int64_t real_us(void)
{
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    uint64_t t = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return (int64_t)((t - 116444736000000000ULL) / 10);
}
static int port_open(const char * name, int baud)
{
    char path[64]; snprintf(path, sizeof(path), "\\\\.\\%s", name);
    QueryPerformanceFrequency(&freq);
    h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if(h == INVALID_HANDLE_VALUE) { fprintf(stderr, "open %s: %lu\n", name, GetLastError()); return -1; }
    DCB dcb; memset(&dcb, 0, sizeof(dcb)); dcb.DCBlength = sizeof(dcb); GetCommState(h, &dcb);
    dcb.BaudRate = baud; dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
    dcb.fOutxCtsFlow = FALSE; dcb.fRtsControl = RTS_CONTROL_ENABLE; dcb.fOutX = FALSE; dcb.fInX = FALSE;
    if(!SetCommState(h, &dcb)) { fprintf(stderr, "SetCommState: %lu\n", GetLastError()); return -1; }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    return 0;
}
static int port_write(const unsigned char * d, int n) { DWORD w = 0; return WriteFile(h, d, n, &w, NULL) ? (int)w : -1; }
static void port_drain(void) { FlushFileBuffers(h); }
static void port_close(void) { CloseHandle(h); }
#else
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <sched.h>
#include <sys/resource.h>
static int fd;
/* SCHED_FIFO: the highest that rtprio allows (root: the maximum) */
static int fifo_prio(void) { struct rlimit l; int m = sched_get_priority_max(SCHED_FIFO); if(geteuid() && !getrlimit(RLIMIT_RTPRIO, &l) && l.rlim_cur < (rlim_t)m) { m = (int)l.rlim_cur; } return m; }
static int64_t now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
static int64_t real_us(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
static speed_t speed(int b)
{
    switch(b) { case 1200: return B1200; case 9600: return B9600; case 19200: return B19200; case 38400: return B38400;
                case 115200: return B115200; default: return B9600; }
}
static int port_open(const char * name, int baud)
{
    if(0 == strncmp(name, "pty:", 4))
    {
        fd = posix_openpt(O_RDWR | O_NOCTTY);
        if(fd < 0 || grantpt(fd) || unlockpt(fd)) { perror("pty"); return -1; }
        struct termios t; tcgetattr(fd, &t); cfmakeraw(&t); tcsetattr(fd, TCSANOW, &t);
        FILE * f = fopen(name + 4, "w"); fprintf(f, "%s\n", ptsname(fd)); fclose(f);
        /* no SCHED_FIFO: a busy waiting RT thread starves the kworker that gives the pty data (seen: 1 s stalls) */
        return 0;
    }
    fd = open(name, O_RDWR | O_NOCTTY);
    if(fd < 0) { perror(name); return -1; }
    struct termios t; tcgetattr(fd, &t); cfmakeraw(&t); cfsetspeed(&t, speed(baud)); t.c_cflag |= CLOCAL | CREAD; tcsetattr(fd, TCSANOW, &t);
    /* no SCHED_FIFO: a busy waiting RT thread starves the kworker that gives the pty data (seen: 1 s stalls) */
    return 0;
}
static int port_write(const unsigned char * d, int n) { return (int)write(fd, d, n); }
static void port_drain(void) { tcdrain(fd); }
static void port_close(void) { close(fd); }
#endif

static uint32_t rnd = 1;
static uint32_t next_rnd(void) { rnd = rnd * 1103515245u + 12345u; return (rnd >> 8) & 0xffffff; }
static void wait_until(int64_t t) { while(now_us() < t) { } }

int main(int argc, char * argv[])
{
    if(argc < 7) { fprintf(stderr, "gapsend PORT BAUD GAP_MS inter|intra REPEAT SEED\n"); return 2; }
    const char * port = argv[1];
    int baud = atoi(argv[2]);
    double gap_ms = atof(argv[3]);
    int intra = (0 == strcmp(argv[4], "intra"));
    int repeat = atoi(argv[5]);
    rnd = (uint32_t)atoi(argv[6]);
    static const double m_inter[] = { 0.25, 0.5, 0.75, 0.9, 1.0, 1.1, 1.25, 1.5, 2.0, 3.0 };
    static const double m_intra[] = { 0.25, 0.5, 0.75, 0.9 };
    const double * m = intra ? m_intra : m_inter;
    int nm = intra ? 4 : 10;
    int n = nm * repeat;
    double * plan = malloc(sizeof(double) * n);
    for(int i = 0; i < n; i ++) { plan[i] = m[i % nm]; }
    for(int i = n - 1; 0 < i; i --) { int j = next_rnd() % (i + 1); double x = plan[i]; plan[i] = plan[j]; plan[j] = x; }
    if(port_open(port, baud)) { return 1; }
    printf("k,mult,intended_us,actual_us,t_end_us\n");
    int64_t gap_us = (int64_t)(gap_ms * 1000);
    int plen = (argc > 8) ? atoi(argv[8]) : 4;          /* packet length (4 .. 256) */
    if(plen < 4 || 256 < plen) { plen = 4; }
    int plen2 = (argc > 9) ? atoi(argv[9]) : plen;      /* length of the odd packets: long / short mixed */
    if(plen2 < 4 || 256 < plen2) { plen2 = plen; }
    /* wire: a real UART; a byte is on the line from the write for 10 bits (8N1): the gaps are
       between the ends and the starts of the bytes on the line, not the returns of write() */
    int64_t char_us = (argc > 7 && 0 == strcmp(argv[7], "wire")) ? (int64_t)(10000000.0 / baud + 0.5) : 0;
    int64_t t_end = now_us();
    wait_until(t_end + 2500000);                         /* the receiver is ready */
    t_end = now_us() - 4 * gap_us;
    for(int k = 0; k < n; k ++)
    {
        unsigned char pk[256];
        int len = (k & 1) ? plen2 : plen;
        memset(pk, 0x33, sizeof(pk));
        pk[0] = 0xA5; pk[1] = (unsigned char)(k >> 8); pk[2] = (unsigned char)k; pk[len - 1] = 0x5A;
        int64_t before = intra ? 3 * gap_us : (int64_t)(plan[k] * gap_us);
        wait_until(t_end + before);
        int64_t start = now_us(), last_wire = 0;
        if(intra)
        {
            int64_t in = (int64_t)(plan[k] * gap_us), last = 0, maxgap = 0;
            for(int b = 0; b < len; b ++)
            {
                if(b) { wait_until(last + in); }
                int64_t t0 = now_us();
                if(b && (t0 - last > maxgap)) { maxgap = t0 - last; }
                if(port_write(&pk[b], 1) != 1) { fprintf(stderr, "write error\n"); return 1; }
                last = char_us ? (t0 + char_us) : now_us();
                last_wire = last;
            }
            start = t_end + maxgap;     /* actual_us: the longest gap between the bytes */
        }
        else if(port_write(pk, len) != len) { fprintf(stderr, "write error\n"); return 1; }
        int64_t end = now_us(), real = real_us();
        if(char_us) { int64_t wire_end = intra ? last_wire : start + len * char_us; real += wire_end - end; end = wire_end; }
        printf("%d,%.2f,%lld,%lld,%lld\n", k, plan[k], (long long)(intra ? (int64_t)(plan[k] * gap_us) : before),
               (long long)(start - t_end), (long long)real);
        t_end = end;
    }
    port_drain();
    wait_until(now_us() + 300000);
    port_close();
    return 0;
}
