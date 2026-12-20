/**
 * Serial Control Class on linux system (termios)
 *
 * @file    SerialControl.cpp
 * @brief   Serial Control Class
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */
#include "Entity.hpp"
#include "SerialControl.hpp"
#include "ComList.hpp"
#include "PipeList.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <list>
#include <memory>
#include <regex>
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
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

using namespace MyEntity;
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

public:
    SerialControlLinux(const char * name, struct Profile & prof);
    virtual ~SerialControlLinux(void);
    virtual std::size_t read(unsigned char * data, std::size_t size);
    virtual std::size_t send(unsigned char * data, std::size_t size);
    virtual bool rts_status(void) const;
    virtual void setRTS(bool rts);
    virtual void close(void);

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
  : profile(prof), rts(true), bit_num(1 + 8), fd(-1), rfd(-1), wfd(-1)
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
    {
        throw std::system_error(errno, std::system_category(), std::string("open: ") + name);
    }
    try
    {
        configure();
        int flags = ::fcntl(fd, F_GETFL);
        if((flags < 0) || (0 != ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK)))
        {
            throw std::system_error(errno, std::system_category(), "fcntl");
        }
    }
    catch(...)
    {
        ::close(fd);
        fd = -1;
        throw;
    }
    { int fds[2]; auto presult = ::pipe(&fds[0]); rfd = fds[0]; wfd = fds[1]; }
    setRTS(false);
}

SerialControlLinux::~SerialControlLinux(void)
{
    close();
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
        ::close(fd);
        fd = -1;
    }
}

SerialControl * SerialControl::createObject(const std::string & name, SerialControl::Profile & profile)
{
    return new SerialControlLinux(name.c_str(), profile);
}

void SerialControl::setHiPriorityThread(void)
{
    pthread_t thread = pthread_self();
    struct sched_param param;
    int policy;
    pthread_getschedparam(thread, &policy, &param);
    policy = SCHED_FIFO;
    param.sched_priority = sched_get_priority_max(SCHED_FIFO);
    if (pthread_setschedparam(thread, policy, &param) == 0) {
//        std::cout << "Thread priority set to highest.\n";
    } else {
//        std::cerr << "Failed to set thread priority. (Are you root?)\n";
    }
#if 0
    if(setpriority(PRIO_PROCESS, 0, -20) != 0)
    {
        printf("Failed to set priority\n");
    }
#endif
}


/* --------------------------------------------------------------------------------<< ComList >>-------------------------------------------------------------------------------- */
/**
 * constractor on ComList: create COM list
 */
ComList::ComList(void)
  : list(0)
{
    auto fp = popen("/bin/ls -l /sys/class/tty/*/device/driver | grep serial |  /bin/awk '{print $9}' | /bin/awk -F'/' '{print $5}'", "r");
    if( nullptr != fp)
    {
        char temp[1024] = {0};
        for(auto msg = fgets(temp, sizeof(temp), fp); (nullptr != msg) ; msg = fgets(temp, sizeof(temp), fp) )
        {
            string dev_name_(msg);
            auto dev_name = std::regex_replace(dev_name_, std::regex("\\n"), "");
            if( std::regex_search(dev_name, std::regex("USB")))
            {
                std::string info("");
                char cmd[1024];
                sprintf(cmd, "/bin/udevadm info /dev/%s | /bin/grep ID_SERIAL | /bin/sed -e 's/^.*ID_SERIAL.*=//'", dev_name.c_str());
                auto fp2 = popen(cmd, "r");
                if(nullptr != fp2)
                {
                    char temp[1024] = {0};
                    auto msg = fgets(temp, sizeof(temp), fp2);
                    if(nullptr != msg)
                    {
                        info = ": ";
                        info += msg;
                        info = std::regex_replace(info, std::regex("\\n"), "");
                    }
                    pclose(fp2);
                }
                dev_name = "/dev/" + dev_name + info;
            }
            else
            {
                dev_name = "/dev/" + dev_name;
            }
            list.push_back(dev_name);
        }
        pclose(fp);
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
