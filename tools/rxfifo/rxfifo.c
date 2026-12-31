/*
 * rxfifo: the receive FIFO level of a Raspberry Pi UART (PL011), so that ekit can see short gaps (#30)
 *
 *   rxfifo PORT [LEVEL]              set it once; another program must have the port open
 *   rxfifo --wait SEC PORT [LEVEL]   the same, wait up to SEC seconds until a program opens the port
 *   rxfifo --hold PORT [LEVEL]       keep the port open and the level set until SIGINT / SIGTERM, then put it back
 *   rxfifo --show PORT               show it
 *     PORT:  /dev/ttyAMAn     LEVEL: 1/8 (default), 1/4, 1/2 (the setting of the Linux driver), 3/4, 7/8
 *
 * The driver sets UARTIFLS to 1/2 when the first program opens the port, so a level that was set
 * before is lost then: set it after the open, or hold the port open. Only the RX bits of UARTIFLS are
 * written. While it holds the port, it clears the exclusive flag (TIOCEXCL) that an ekit leaves when it is
 * killed: without this the port would stay busy until rxfifo ends (#31). Root only (/dev/mem). The address is the one of the driver (/sys/class/tty/PORT/iomem_base).
 */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <signal.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>

#define IFLS     0x34           /* UARTIFLS: bits 2:0 TX, 5:3 RX */
#define RX_MASK  0x38u

static const char * const levels[] = { "1/8", "1/4", "1/2", "3/4", "7/8" };

static int usage(void)
{
    fprintf(stderr, "usage: rxfifo [--hold | --show | --wait SEC] /dev/ttyAMAn [1/8 | 1/4 | 1/2 | 3/4 | 7/8]\n");
    return 2;
}

/* is the port open in another process? */
static int opened(dev_t rdev)
{
    int found = 0;
    DIR * proc = opendir("/proc");
    struct dirent * p, * e;
    while(proc && !found && NULL != (p = readdir(proc)))
    {
        char dir[300];
        if(!isdigit((unsigned char)p->d_name[0]) || atoi(p->d_name) == (int)getpid()) { continue; }
        snprintf(dir, sizeof(dir), "/proc/%s/fd", p->d_name);
        DIR * fds = opendir(dir);
        while(fds && !found && NULL != (e = readdir(fds)))
        {
            struct stat st;
            if('.' != e->d_name[0] && 0 == fstatat(dirfd(fds), e->d_name, &st, 0) && S_ISCHR(st.st_mode) && st.st_rdev == rdev) { found = 1; }
        }
        if(fds) { closedir(fds); }
    }
    if(proc) { closedir(proc); }
    return found;
}

/* the exclusive flag stays until the last close of the port, and that is ours: clear it when its owner is gone.
   ekit locks the port (flock) as long as it runs, so the lock is tried first (/proc only when it is free) */
static void free_exclusive(int fd, dev_t rdev)
{
    int excl = 0;
    if(ioctl(fd, TIOCGEXCL, &excl) || !excl || flock(fd, LOCK_EX | LOCK_NB)) { return; }
    if(!opened(rdev)) { ioctl(fd, TIOCNXCL); }
    flock(fd, LOCK_UN);
}

int main(int argc, char * argv[])
{
    int hold = 0, show = 0, level = 0, n = 1;
    double wait = 0;
    if(n < argc && 0 == strcmp(argv[n], "--hold")) { hold = 1; n ++; }
    else if(n < argc && 0 == strcmp(argv[n], "--show")) { show = 1; n ++; }
    else if(n + 1 < argc && 0 == strcmp(argv[n], "--wait")) { wait = atof(argv[n + 1]); n += 2; }
    if(n >= argc || argc > n + 2) { return usage(); }
    const char * port = argv[n];
    if(n + 1 < argc)
    {
        for(level = 0; level < 5 && strcmp(argv[n + 1], levels[level]); level ++) { }
        if(5 == level) { return usage(); }
    }

    /* a link such as /dev/serial0: the name of the driver */
    char real[4096], path[4200];
    if(!realpath(port, real)) { perror(port); return 1; }
    const char * name = strrchr(real, '/') + 1;
    if(strncmp(name, "ttyAMA", 6)) { fprintf(stderr, "%s: not a PL011 (ttyAMA)\n", port); return 1; }
    unsigned long long base = 0;
    snprintf(path, sizeof(path), "/sys/class/tty/%s/iomem_base", name);
    FILE * f = fopen(path, "r");
    if(!f) { perror(path); return 1; }
    if(1 != fscanf(f, "%llx", &base)) { base = 0; }
    fclose(f);
    if(!base) { fprintf(stderr, "%s: no address\n", path); return 1; }

    struct stat st;
    if(stat(real, &st)) { perror(real); return 1; }
    if(!hold && !show)
    {
        while(!opened(st.st_rdev))
        {
            if(wait <= 0) { fprintf(stderr, "%s: not open in any program, the setting would be lost at the next open (--wait, --hold)\n", port); return 1; }
            usleep(50000);
            wait -= 0.05;
        }
    }
    /* the port stays open while its registers are used (its clock is on) */
    int fd = open(real, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if(fd < 0) { perror(real); return 1; }
    int mem = open("/dev/mem", O_RDWR | O_SYNC);
    if(mem < 0) { perror("/dev/mem"); return 1; }
    unsigned long long page = (unsigned long long)sysconf(_SC_PAGESIZE), off = base & (page - 1);
    char * map = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_SHARED, mem, (off_t)(base - off));
    if(MAP_FAILED == map) { perror("mmap /dev/mem"); return 1; }
    volatile uint32_t * ifls = (volatile uint32_t *)(map + off + IFLS);

    uint32_t old = *ifls;
    if((old & ~0x3fu) || 4 < (old & 7) || 4 < ((old & RX_MASK) >> 3))
    {
        fprintf(stderr, "%s: UARTIFLS = 0x%x: not as expected, nothing written\n", port, old);
        return 1;
    }
    if(show) { printf("%s: RX FIFO level %s\n", port, levels[(old & RX_MASK) >> 3]); return 0; }

    sigset_t set;
    sigemptyset(&set); sigaddset(&set, SIGINT); sigaddset(&set, SIGTERM); sigaddset(&set, SIGHUP);
    sigprocmask(SIG_BLOCK, &set, NULL);
    *ifls = (old & ~RX_MASK) | ((uint32_t)level << 3);
    uint32_t now = *ifls;
    printf("%s: RX FIFO level %s -> %s%s\n", port, levels[(old & RX_MASK) >> 3], levels[(now & RX_MASK) >> 3], hold ? " (held)" : "");
    fflush(stdout);
    if((int)((now & RX_MASK) >> 3) != level) { fprintf(stderr, "%s: the level was not taken\n", port); return 1; }
    if(hold)
    {
        const struct timespec sec = { 1, 0 };
        while(sigtimedwait(&set, NULL, &sec) < 0) { free_exclusive(fd, st.st_rdev); }
        *ifls = (*ifls & ~RX_MASK) | (old & RX_MASK);
    }
    return 0;
}
