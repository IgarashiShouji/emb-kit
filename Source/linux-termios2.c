/**
 * set a non standard baud rate with termios2 (BOTHER)
 *
 * @file    linux-termios2.c
 * @brief   kept in its own file: <asm/termbits.h> conflicts with <termios.h>
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 */
#include <asm/termbits.h>
#include <sys/ioctl.h>

/**
 * @param fd    opened tty
 * @param baud  baud rate [bps]
 * @return 0: success, -1: error (errno is set)
 */
int linux_set_custom_baud(int fd, unsigned int baud)
{
    struct termios2 tio;
    if(0 != ioctl(fd, TCGETS2, &tio))
    {
        return -1;
    }
    tio.c_cflag &= ~CBAUD;
    tio.c_cflag |= BOTHER;
    tio.c_cflag &= ~(CBAUD << IBSHIFT);
    tio.c_cflag |= (BOTHER << IBSHIFT);
    tio.c_ispeed = baud;
    tio.c_ospeed = baud;
    return ioctl(fd, TCSETS2, &tio);
}
