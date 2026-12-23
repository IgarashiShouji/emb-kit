/**
 * Serial Control Class on linux system (termios)
 *
 * @file    SerialControl.cpp
 * @brief   Serial Control Class
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */
#include "SerialControl.hpp"
#include "ComList.hpp"
#include "PipeList.hpp"
#include "pack.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <string>
#include <thread>

#include <cerrno>
#include <csignal>
#include <system_error>

#include <fcntl.h>
#include <iconv.h>
#include <linux/serial.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/eventfd.h>
#include <sys/resource.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <termios.h>
#include <unistd.h>

using namespace std;

extern "C" int linux_set_custom_baud(int fd, unsigned int baud);   /* linux-termios2.c */


/* --------------------------------------------------------------------------------<< Serial Control >>-------------------------------------------------------------------------------- */
class SerialControlLinux : public SerialControl
{
protected:
    struct Profile profile;
    bool rts;
    unsigned char bit_num;
    int fd;
    int rfd;
    int wfd;
    int efd;        /* eventfd: wake() (#7) */
    bool lowlat_set;    /* ASYNC_LOW_LATENCY was set by this object: cleared again on close (#7) */

public:
    SerialControlLinux(const char * name, struct Profile & prof);
    virtual ~SerialControlLinux(void);
    virtual std::size_t read(unsigned char * data, std::size_t size);
    virtual std::size_t send(unsigned char * data, std::size_t size);
    virtual bool rts_status(void) const;
    virtual void setRTS(bool rts);
    virtual void close(void);
    virtual int read_for(unsigned char * data, std::size_t size, long long timeout_us, std::size_t & len);
    virtual void wake(void);
    virtual bool has_read_for(void) const { return true; }

protected:
    static speed_t toSpeed(unsigned int baud);
    void configure(void);
};

/**
 * standard baud rate -> termios speed (0: not a standard rate)
 */
speed_t SerialControlLinux::toSpeed(unsigned int baud)
{
    switch(baud)
    {
    case 50:      return B50;       case 75:      return B75;       case 110:     return B110;
    case 134:     return B134;      case 150:     return B150;      case 200:     return B200;
    case 300:     return B300;      case 600:     return B600;      case 1200:    return B1200;
    case 1800:    return B1800;     case 2400:    return B2400;     case 4800:    return B4800;
    case 9600:    return B9600;     case 19200:   return B19200;    case 38400:   return B38400;
    case 57600:   return B57600;    case 115200:  return B115200;   case 230400:  return B230400;
    case 460800:  return B460800;   case 500000:  return B500000;   case 576000:  return B576000;
    case 921600:  return B921600;   case 1000000: return B1000000;  case 1152000: return B1152000;
    case 1500000: return B1500000;  case 2000000: return B2000000;  case 2500000: return B2500000;
    case 3000000: return B3000000;  case 3500000: return B3500000;  case 4000000: return B4000000;
    default: break;
    }
    return 0;
}

/**
 * raw mode, 8bit, no flow control, parity / stop bit / baud rate from profile
 * (same settings as boost::asio::serial_port)
 */
void SerialControlLinux::configure(void)
{
    struct termios ios;
    if(0 != ::tcgetattr(fd, &ios))
    {
        throw std::system_error(errno, std::system_category(), "tcgetattr");
    }
    ios.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF);
    ios.c_oflag &= ~OPOST;
    ios.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    ios.c_cflag &= ~(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS);
    ios.c_cflag |= CS8 | CREAD | CLOCAL;
    ios.c_cc[VMIN]  = 1;
    ios.c_cc[VTIME] = 0;
    switch(profile.parity)
    {
        case odd:   ios.c_iflag &= ~(IGNPAR | PARMRK); ios.c_iflag |= INPCK; ios.c_cflag |= (PARENB | PARODD); break;
        case even:  ios.c_iflag &= ~(IGNPAR | PARMRK); ios.c_iflag |= INPCK; ios.c_cflag |= PARENB;            break;
        case none:
        default:    ios.c_iflag |= IGNPAR;                                                                      break;
    }
    if(two == profile.stop)
    {
        ios.c_cflag |= CSTOPB;
    }
    speed_t speed = toSpeed(profile.baud);
    ::cfsetispeed(&ios, (0 != speed ? speed : B38400));
    ::cfsetospeed(&ios, (0 != speed ? speed : B38400));
    if(0 != ::tcsetattr(fd, TCSANOW, &ios))
    {
        throw std::system_error(errno, std::system_category(), "tcsetattr");
    }
    if((0 == speed) && (0 != linux_set_custom_baud(fd, profile.baud)))
    {
        throw std::system_error(errno, std::system_category(), "baud rate " + std::to_string(profile.baud));
    }
}

SerialControlLinux::SerialControlLinux(const char * name, struct Profile & prof)
  : profile(prof), rts(true), bit_num(1 + 8), fd(-1), rfd(-1), wfd(-1), efd(-1), lowlat_set(false)
{
    bit_num += profile.stop;
    bit_num += (profile.parity != none ? 1 : 0);
    if(0 == profile.baud)
    {
        throw std::invalid_argument(std::string("baud rate is 0: ") + name);
    }
    /* O_NONBLOCK: do not wait for DCD on open */
    fd = ::open(name, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if(fd < 0)
    {   /* EBUSY: another program holds the tty with TIOCEXCL */
        throw std::system_error(errno, std::system_category(), std::string("open: ") + name);
    }
    bool excl = false;
    try
    {
        /* #22: a port in use by another program (or opened twice in this one) is busy, before
           the settings are touched. flock: ekit / smon and the programs that lock the tty, which
           ever opened it first (root too). TIOCEXCL: any program that opens it later gets EBUSY
           (except root). A program that opened it before without a lock is not found.
           TIOCEXCL stays until the last close of the tty (a pty of socat is held open by socat):
           close() clears it with TIOCNXCL. */
        if(0 != ::flock(fd, LOCK_EX | LOCK_NB))
        {
            int err = (EWOULDBLOCK == errno) ? EBUSY : errno;
            throw std::system_error(err, std::system_category(), std::string("open: ") + name);
        }
        if(0 != ::ioctl(fd, TIOCEXCL))
        {
            throw std::system_error(errno, std::system_category(), std::string("TIOCEXCL: ") + name);
        }
        excl = true;
        configure();
        int flags = ::fcntl(fd, F_GETFL);
        if((flags < 0) || (0 != ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK)))
        {
            throw std::system_error(errno, std::system_category(), "fcntl");
        }
    }
    catch(...)
    {
        if(excl) { ::ioctl(fd, TIOCNXCL); }      /* not when busy: the exclusion is the other program's */
        ::close(fd);
        fd = -1;
        throw;
    }
    { int fds[2]; auto presult = ::pipe(&fds[0]); rfd = fds[0]; wfd = fds[1]; }
    efd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if(profile.lowlat)
    {   /* #7: a USB serial converter keeps the received bytes for its latency timer (FTDI: 16 ms),
           so the gaps between frames cannot be seen. ASYNC_LOW_LATENCY (a flag that any user may
           set) makes it 1 ms (ftdi_sio). Not supported by the driver: nothing is done. */
        struct serial_struct ss;
        if((0 == ::ioctl(fd, TIOCGSERIAL, &ss)) && !(ss.flags & ASYNC_LOW_LATENCY))
        {
            ss.flags |= ASYNC_LOW_LATENCY;
            lowlat_set = (0 == ::ioctl(fd, TIOCSSERIAL, &ss));
        }
    }
    setRTS(false);
}

SerialControlLinux::~SerialControlLinux(void)
{
    close();
    if(0 <= efd) { ::close(efd); efd = -1; }
}

/* #7: one thread waits for the data and for the time outs (ppoll, us), and reads all that is there:
   data that is there is never taken for a gap, however late the thread runs */
int SerialControlLinux::read_for(unsigned char * data, std::size_t size, long long timeout_us, std::size_t & len)
{
    len = 0;
    const int sfd = fd;     /* close() may reset fd from another thread */
    if((sfd < 0) || (rfd < 0)) { return -1; }
    struct pollfd fds[3] = { { rfd, POLLIN, 0 }, { sfd, POLLIN, 0 }, { efd, POLLIN, 0 } };
    struct timespec ts, * pts = nullptr;
    if(0 <= timeout_us)
    {
        ts.tv_sec  = static_cast<time_t>(timeout_us / 1000000);
        ts.tv_nsec = static_cast<long>((timeout_us % 1000000) * 1000);
        pts = &ts;
    }
    int result;
    do { result = ::ppoll(fds, (0 <= efd) ? 3 : 2, pts, nullptr); } while((result < 0) && (EINTR == errno));
    if(result < 0) { return -1; }
    if(fds[0].revents)
    {
        ::close(wfd);
        ::close(rfd);
        wfd = rfd = -1;
        return -1;
    }
    if((0 <= efd) && (fds[2].revents & POLLIN))
    {
        uint64_t count;
        auto rlen = ::read(efd, &count, sizeof(count));
        (void)rlen;
    }
    if(fds[1].revents & (POLLIN | POLLERR | POLLHUP))
    {
        ssize_t rlen;
        do { rlen = ::read(sfd, data, size); } while((rlen < 0) && (EINTR == errno));
        if(rlen <= 0) { return -1; }
        len = static_cast<size_t>(rlen);
        return 1;
    }
    return 0;
}

void SerialControlLinux::wake(void)
{
    if(0 <= efd)
    {
        uint64_t one = 1;
        auto wlen = ::write(efd, &one, sizeof(one));
        (void)wlen;
    }
}

std::size_t SerialControlLinux::read(unsigned char * data, std::size_t size)
{
    size_t rd_size = 0;
    const int sfd = fd;     /* close() may reset fd from another thread */
    if((0 <= sfd) && (0 <= rfd))
    {
        fd_set readfds;
        int max_fd = max(sfd, rfd);
        int activity;
        do
        {
            FD_ZERO(&readfds);
            FD_SET(rfd, &readfds);
            FD_SET(sfd, &readfds);
            activity = select(max_fd + 1, &readfds, nullptr, nullptr, nullptr);
        } while((activity < 0) && (EINTR == errno));
        if(0 <= activity)
        {
            if(FD_ISSET(rfd, &readfds))
            {
                ::close(wfd);
                ::close(rfd);
                wfd = rfd = -1;
                return rd_size;
            }
            if(FD_ISSET(sfd, &readfds))
            {
                ssize_t len;
                do { len = ::read(sfd, data, size); } while((len < 0) && (EINTR == errno));
                if(0 < len)
                {
                    rd_size = static_cast<size_t>(len);
                }
            }
        }
    }
    return rd_size;
}

std::size_t SerialControlLinux::send(unsigned char * data, std::size_t size)
{
    size_t wr_size = 0;
    if(0 <= fd)
    {
        setRTS(true);
        unsigned int send_time = (((bit_num * 1000000) / profile.baud) * size) + ((2 * 100000) / profile.baud);
        while(wr_size < size)
        {
            auto len = ::write(fd, &(data[wr_size]), size - wr_size);
            if(len < 0)
            {
                if(EINTR == errno) { continue; }
                break;
            }
            wr_size += static_cast<size_t>(len);
        }
        std::this_thread::sleep_for(std::chrono::microseconds(send_time));
        setRTS(false);
    }
    return wr_size;
}

bool SerialControlLinux::rts_status(void) const
{
    return rts;
}

void SerialControlLinux::setRTS(bool rts)
{
    if(profile.rtsctrl)
    {
        if(rts)
        {
            if(!this->rts)
            {   /* RTS: false -> true */
                int data = TIOCM_RTS;
                ioctl(fd, TIOCMBIS, &data);
            }
        }
        else
        {
            if(this->rts)
            {   /* RTS: true -> false */
                int data = TIOCM_RTS;
                ioctl(fd, TIOCMBIC, &data);
            }
        }
    }
    this->rts = rts;
}

void SerialControlLinux::close(void)
{
    if(0 <= fd)
    {
        if(0 <= wfd)
        {
            uint8_t data[] = {"close"};
            auto wlen = ::write(wfd, data, sizeof(data));
        }
        if(lowlat_set)
        {   /* #7: as it was before this program */
            struct serial_struct ss;
            if(0 == ::ioctl(fd, TIOCGSERIAL, &ss))
            {
                ss.flags &= ~ASYNC_LOW_LATENCY;
                ::ioctl(fd, TIOCSSERIAL, &ss);
            }
            lowlat_set = false;
        }
        ::ioctl(fd, TIOCNXCL);                  /* #22: TIOCEXCL of the constructor */
        ::close(fd);
        fd = -1;
    }
}

SerialControl * SerialControl::createObject(const std::string & name, SerialControl::Profile & profile)
{
    return new SerialControlLinux(name.c_str(), profile);
}

bool SerialControl::setHiPriorityThread(int cpu)
{
    pthread_t thread = pthread_self();
    bool ok = true;
    if(0 <= cpu)
    {   /* #7: on that CPU only (e.g. one kept free with isolcpus=N); no root needed */
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(cpu, &set);
        ok = (0 == pthread_setaffinity_np(thread, sizeof(set), &set));
    }
    /* SCHED_FIFO: root, or a user with rtprio in /etc/security/limits.conf (the highest it allows) */
    struct sched_param param;
    param.sched_priority = sched_get_priority_max(SCHED_FIFO);
    struct rlimit lim;
    if((0 != geteuid()) && (0 == getrlimit(RLIMIT_RTPRIO, &lim)) && (lim.rlim_cur < static_cast<rlim_t>(param.sched_priority)))
    {
        param.sched_priority = static_cast<int>(lim.rlim_cur);
    }
    if((param.sched_priority <= 0) || (0 != pthread_setschedparam(thread, SCHED_FIFO, &param))) { ok = false; }
    return ok;
#if 0
    if(setpriority(PRIO_PROCESS, 0, -20) != 0)
    {
        printf("Failed to set priority\n");
    }
#endif
}


/* --------------------------------------------------------------------------------<< ComList >>-------------------------------------------------------------------------------- */
namespace
{
    /* the first line of a small file in /sys ("" if it cannot be read) */
    std::string read_line(const std::filesystem::path & path)
    {
        std::ifstream in(path);
        std::string line;
        if(in) { std::getline(in, line); }
        return line;
    }

    /* ID_SERIAL of a tty from the udev database (/run/udev/data/cMAJOR:MINOR), "" if none */
    std::string udev_id_serial(const std::filesystem::path & tty)
    {
        auto dev = read_line(tty / "dev");                       /* "188:0" */
        if(dev.empty()) { return ""; }
        std::ifstream in("/run/udev/data/c" + dev);
        std::string line;
        while(std::getline(in, line))
        {
            static const std::string key("E:ID_SERIAL=");
            if(0 == line.compare(0, key.size(), key)) { return line.substr(key.size()); }
        }
        return "";
    }

    /* names in natural order: ttyS2 before ttyS10 */
    bool natural_less(const std::string & a, const std::string & b)
    {
        size_t i = 0, j = 0;
        while((i < a.size()) && (j < b.size()))
        {
            if(isdigit(static_cast<unsigned char>(a[i])) && isdigit(static_cast<unsigned char>(b[j])))
            {
                size_t ie = i, je = j;
                while((ie < a.size()) && isdigit(static_cast<unsigned char>(a[ie]))) { ie ++; }
                while((je < b.size()) && isdigit(static_cast<unsigned char>(b[je]))) { je ++; }
                auto na = std::stoull(a.substr(i, ie - i)), nb = std::stoull(b.substr(j, je - j));
                if(na != nb) { return na < nb; }
                i = ie; j = je;
            }
            else
            {
                if(a[i] != b[j]) { return a[i] < b[j]; }
                i ++; j ++;
            }
        }
        return a.size() < b.size();
    }
}

/**
 * constractor on ComList: create COM list
 *
 * The ttys in /sys/class/tty that have a device (a UART, a USB serial, ...), whatever the driver
 * (pl011 of the Raspberry Pi, 8250, ftdi_sio, cdc_acm, ...). A UART of type 0 (PORT_UNKNOWN: the
 * port is not there, like most of ttyS0-ttyS31) is left out. ID_SERIAL of udev is added after
 * the name when there is one ("/dev/ttyUSB0: FTDI_FT232R_USB_UART_A1B2C3").
 */
ComList::ComList(void)
  : list(0)
{
    std::list<std::string> names;
    std::error_code ec;
    for(const auto & entry : std::filesystem::directory_iterator("/sys/class/tty", ec))
    {
        const auto & tty = entry.path();
        if(!std::filesystem::exists(tty / "device", ec)) { continue; }      /* virtual: tty0, pts, ... */
        auto type = read_line(tty / "type");
        if(type == "0") { continue; }                                        /* UART not there */
        names.push_back(tty.filename().string());
    }
    names.sort(natural_less);
    for(const auto & name : names)
    {
        auto info = udev_id_serial(std::filesystem::path("/sys/class/tty") / name);
        list.push_back("/dev/" + name + (info.empty() ? "" : ": " + info));
    }
}

/**
 * destractor on comlist
 */
ComList::~ComList(void)
{
}

/**
 * reference of COM list
 */
std::list<std::string> & ComList::ref(void)
{
    return list;
}

/**
 * I2C buses: /sys/class/i2c-dev/i2c-N, as "i2c:N: NAME" (NAME: the name of the adapter)
 */
std::list<std::string> i2c_port_list(void)
{
    std::list<std::string> names, list;
    std::error_code ec;
    for(const auto & entry : std::filesystem::directory_iterator("/sys/class/i2c-dev", ec))
    {
        auto name = entry.path().filename().string();                      /* "i2c-1" */
        if(0 == name.compare(0, 4, "i2c-")) { names.push_back(name); }
    }
    names.sort(natural_less);
    for(const auto & name : names)
    {
        auto dir  = std::filesystem::path("/sys/class/i2c-dev") / name;
        auto info = read_line(dir / "name");
        if(info.empty()) { info = read_line(dir / "device" / "name"); }
        list.push_back("i2c:" + name.substr(4) + (info.empty() ? "" : ": " + info));
    }
    return list;
}

/**
 * SPI devices: /sys/class/spidev/spidevB.C, as "spi:B.C"
 */
std::list<std::string> spi_port_list(void)
{
    std::list<std::string> names, list;
    std::error_code ec;
    for(const auto & entry : std::filesystem::directory_iterator("/sys/class/spidev", ec))
    {
        auto name = entry.path().filename().string();                      /* "spidev0.0" */
        if(0 == name.compare(0, 6, "spidev")) { names.push_back(name); }
    }
    names.sort(natural_less);
    for(const auto & name : names) { list.push_back("spi:" + name.substr(6)); }
    return list;
}

namespace
{
    /* the device file of a line of the port list: "/dev/ttyUSB0: INFO" -> "/dev/ttyUSB0",
       "i2c:1: NAME" -> "/dev/i2c-1", "spi:0.0" -> "/dev/spidev0.0" */
    std::string port_device(const std::string & line)
    {
        if((0 == line.compare(0, 4, "i2c:")) || (0 == line.compare(0, 4, "spi:")))
        {
            auto end  = line.find(':', 4);
            auto spec = line.substr(4, (end == std::string::npos) ? std::string::npos : end - 4);
            return ((line[0] == 'i') ? "/dev/i2c-" : "/dev/spidev") + spec;
        }
        auto end = line.find(": ");
        return line.substr(0, end);
    }

    /* device file -> "NAME PID" of the processes that have it open, in the order of the PIDs */
    std::map<std::string, std::list<std::string>> open_devices(void)
    {
        std::map<unsigned long, std::string> procs;             /* PID -> /proc/PID */
        std::error_code ec;
        for(const auto & entry : std::filesystem::directory_iterator("/proc", ec))
        {
            auto name = entry.path().filename().string();
            if(name.empty() || !std::all_of(name.begin(), name.end(), [](char c) { return isdigit(static_cast<unsigned char>(c)); })) { continue; }
            procs[std::stoul(name)] = entry.path().string();
        }
        std::map<std::string, std::list<std::string>> users;
        for(const auto & proc : procs)
        {
            std::set<std::string> devs;
            std::error_code fec;                                /* other users' processes: permission denied */
            for(const auto & fd : std::filesystem::directory_iterator(proc.second + "/fd", fec))
            {
                std::error_code lec;
                auto target = std::filesystem::read_symlink(fd.path(), lec);
                if(!lec && (0 == target.string().compare(0, 5, "/dev/"))) { devs.insert(target.string()); }
            }
            if(devs.empty()) { continue; }
            auto comm = read_line(std::filesystem::path(proc.second) / "comm");
            for(const auto & dev : devs) { users[dev].push_back(comm + " " + std::to_string(proc.first)); }
        }
        return users;
    }
}

/**
 * #23: "*" and the processes for a port in use, " " for the others
 */
std::list<std::string> mark_open_ports(const std::list<std::string> & list)
{
    auto users = open_devices();
    std::list<std::string> result;
    for(const auto & line : list)
    {
        std::error_code ec;
        auto dev = std::filesystem::path(port_device(line));
        auto real = std::filesystem::canonical(dev, ec);        /* a link in /dev/serial/by-id, ... */
        auto it = users.find(ec ? dev.string() : real.string());
        if(it == users.end()) { result.push_back(" " + line); continue; }
        std::string who;
        for(const auto & user : it->second) { who += (who.empty() ? "" : ", ") + user; }
        result.push_back("*" + line + " (" + who + ")");
    }
    return result;
}


/* --------------------------------------------------------------------------------<< PipeList >>-------------------------------------------------------------------------------- */
/**
 * constractor on PipeList: create pipe name list
 */
PipeList::PipeList(void)
{
}

/**
 * destractor on PipeList
 */
PipeList::~PipeList(void)
{
}

/**
 * reference of COM list
 */
std::list<std::string> & PipeList::ref(void)
{
    return list;
}


/* --------------------------------------------------------------------------------<< Core on posix >>-------------------------------------------------------------------------------- */
class CorePosix : public Core
{
protected:
    int  rfd;
    int  wfd;
    bool raw;

public:
    CorePosix(void);
    virtual ~CorePosix(void);
    virtual void gets(std::string & str);
    virtual bool rawkey(bool on);
    virtual bool term_size(int & rows, int & cols);
};

/* the terminal before the key mode: restored at the end, and by a signal (Ctrl-C) */
static struct termios saved_termios;
static volatile sig_atomic_t saved_termios_valid = 0;

static void restore_termios(void)
{
    if(saved_termios_valid) { tcsetattr(0, TCSANOW, &saved_termios); }
}

static void restore_termios_signal(int sig)
{
    restore_termios();
    signal(sig, SIG_DFL);
    raise(sig);
}

CorePosix::CorePosix(void)
  : raw(false)
{
    int fds[2];
    auto presult = ::pipe(&fds[0]);
    rfd = fds[0];
    wfd = fds[1];
}

CorePosix::~CorePosix(void)
{
    rawkey(false);
    uint8_t data[] = {"close"};
    auto wlen = ::write(wfd, data, sizeof(data));
}

void CorePosix::gets(std::string & str)
{
    size_t rd_size = 0;
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(rfd, &readfds);
    FD_SET(0, &readfds);
    int max_fd = max(0, rfd);
    int activity = select(max_fd + 1, &readfds, nullptr, nullptr, nullptr);
    if(0 <= activity)
    {
        if(FD_ISSET(rfd, &readfds))
        {
            ::close(wfd);
            ::close(rfd);
            return;
        }
        if(FD_ISSET(0, &readfds))
        {
            if(raw)
            {
                /* the bytes of the keys typed: one key, or an escape sequence (cursor keys) */
                char buf[64];
                auto len = ::read(0, buf, sizeof(buf));
                if(0 < len) { str.assign(buf, len); }
                else        { std::cin.setstate(std::ios::eofbit); }
            }
            else
            {
                std::getline(std::cin, str);
            }
        }
    }
}

bool CorePosix::rawkey(bool on)
{
    if(on)
    {
        if(raw)                                             { return true; }
        if(!isatty(0))                                      { return false; }
        if(0 != tcgetattr(0, &saved_termios))               { return false; }
        saved_termios_valid = 1;
        struct termios t = saved_termios;
        t.c_lflag &= ~(ICANON | ECHO);                      /* ISIG stays: Ctrl-C still stops */
        t.c_cc[VMIN]  = 1;
        t.c_cc[VTIME] = 0;
        if(0 != tcsetattr(0, TCSANOW, &t))                  { return false; }
        signal(SIGINT,  restore_termios_signal);
        signal(SIGTERM, restore_termios_signal);
        signal(SIGHUP,  restore_termios_signal);
        signal(SIGQUIT, restore_termios_signal);
        raw = true;
        return true;
    }
    if(raw)
    {
        restore_termios();
        signal(SIGINT,  SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGHUP,  SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        raw = false;
    }
    return true;
}

bool CorePosix::term_size(int & rows, int & cols)
{
    struct winsize ws;
    if((0 == ioctl(1, TIOCGWINSZ, &ws)) || (0 == ioctl(0, TIOCGWINSZ, &ws)))
    {
        if((0 < ws.ws_row) && (0 < ws.ws_col))
        {
            rows = ws.ws_row;
            cols = ws.ws_col;
            return true;
        }
    }
    return false;
}

Core * Core::createObject(void)
{
    static Core * core = nullptr;
    if(nullptr == core)
    {
        core = new CorePosix();
    }
    return core;
}
/* --------------------------------------------------------------------------------<< pack: the OS parts >>-------------------------------------------------------------------------------- */
namespace pack
{

bool random_bytes(void * buf, size_t size)
{
    int fd = ::open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if(fd < 0) { return false; }
    auto p = static_cast<unsigned char *>(buf);
    while(0 < size)
    {
        auto len = ::read(fd, p, size);
        if(len < 0 && EINTR == errno) { continue; }
        if(len <= 0) { ::close(fd); return false; }
        p += len;
        size -= static_cast<size_t>(len);
    }
    ::close(fd);
    return true;
}

bool read_password(const std::string & prompt, std::string & out)
{
    if(!isatty(0))                                          { return false; }
    if(0 != tcgetattr(0, &saved_termios))                   { return false; }
    saved_termios_valid = 1;
    struct termios t = saved_termios;
    t.c_lflag &= ~(ECHO);                                   /* a line, not shown; ISIG stays: Ctrl-C still stops */
    t.c_lflag |= ECHONL;
    signal(SIGINT,  restore_termios_signal);
    signal(SIGTERM, restore_termios_signal);
    signal(SIGHUP,  restore_termios_signal);
    signal(SIGQUIT, restore_termios_signal);
    tcsetattr(0, TCSANOW, &t);
    std::cerr << prompt << std::flush;
    bool ok = static_cast<bool>(std::getline(std::cin, out));
    restore_termios();
    saved_termios_valid = 0;
    signal(SIGINT,  SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    signal(SIGHUP,  SIG_DFL);
    signal(SIGQUIT, SIG_DFL);
    if(!ok) { std::cerr << std::endl; }
    return ok;
}

std::string getenv_utf8(const char * name)
{
    const char * value = getenv(name);
    return (nullptr != value) ? std::string(value) : std::string();
}

}   /* namespace pack */
