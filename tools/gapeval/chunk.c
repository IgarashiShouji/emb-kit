/* chunk: how a looped back UART gives the bytes to a program: write N bytes, read() with times */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
int main(int argc, char * argv[])
{
    int fd = open(argv[1], O_RDWR | O_NOCTTY); int n = atoi(argv[2]);
    struct termios t; tcgetattr(fd, &t); cfmakeraw(&t); int bd = argc > 3 ? atoi(argv[3]) : 38400; cfsetspeed(&t, bd == 1200 ? B1200 : bd == 9600 ? B9600 : bd == 19200 ? B19200 : bd == 115200 ? B115200 : B38400); t.c_cc[VMIN] = 1; t.c_cc[VTIME] = 0; tcsetattr(fd, TCSANOW, &t);
    tcflush(fd, TCIOFLUSH);
    unsigned char b[512]; memset(b, 0x55, sizeof(b));
    double t0 = now(); write(fd, b, n); int got = 0;
    printf("write %d bytes at %d (line time %.2f ms, 32 bits %.3f ms)\n", n, bd, n * 10000.0 / bd, 32000.0 / bd);
    while(got < n) { int r = read(fd, b, sizeof(b)); double t1 = now(); if(r <= 0) break; got += r;
        printf("  +%7.3f ms  %3d bytes (total %3d, on the line until %7.3f ms)\n", (t1 - t0) / 1000, r, got, got * 10000.0 / bd); }
    return 0;
}
