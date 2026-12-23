/* lowlat PORT on|off: ASYNC_LOW_LATENCY with TIOCSSERIAL (ftdi_sio: latency timer 1 ms; no root) */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/serial.h>
int main(int argc, char * argv[])
{
    int fd = open(argv[1], O_RDWR | O_NOCTTY | O_NONBLOCK); struct serial_struct ss;
    if(fd < 0 || ioctl(fd, TIOCGSERIAL, &ss)) { perror("TIOCGSERIAL"); return 1; }
    if(0 == strcmp(argv[2], "on")) ss.flags |= ASYNC_LOW_LATENCY; else ss.flags &= ~ASYNC_LOW_LATENCY;
    if(ioctl(fd, TIOCSSERIAL, &ss)) { perror("TIOCSSERIAL"); return 1; }
    ioctl(fd, TIOCGSERIAL, &ss); printf("%s: low_latency %s\n", argv[1], (ss.flags & ASYNC_LOW_LATENCY) ? "on" : "off");
    return 0;
}
