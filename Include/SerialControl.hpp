/**
 * Serial Control Class
 *
 * @file   SerialControl.hpp
 * @brief  Serial Control for half-duplex
 * @author Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#ifndef __SerialControl_cpp__
#define __SerialControl_cpp__

#include <string>
#include <stdlib.h>

class SerialControl
{
public:
    enum BaudRate
    {
        BR1200   = 1200,
        BR9600   = 9600,
        BR19200  = 19200,
        BR38400  = 38400,
        BR115200 = 115200
    };
    enum Parity
    {
        none,
        odd,
        even
    };
    enum StopBit
    {
        one = 1,
        two = 2
    };
    struct Profile
    {
        unsigned int    baud;
        enum Parity     parity;
        enum StopBit    stop;
        bool            rtsctrl;
        bool            lowlat;     /* Linux: ASYNC_LOW_LATENCY while open (USB serial: latency 1 ms; #7) */
    };

public:
    static SerialControl * createObject(const std::string & name, SerialControl::Profile & profile);
    virtual std::size_t read(unsigned char * data, std::size_t size) = 0;
    virtual std::size_t send(unsigned char * data, std::size_t size) = 0;
    virtual bool rts_status(void) const = 0;
    virtual void setRTS(bool rts) = 0;
    virtual void close(void) = 0;
    /* #7: wait up to timeout_us (< 0: no limit) for data and read what is there (size at most):
       1: data (len), 0: time out or wake(), -1: closed or an error, -2: not supported (use read) */
    virtual int read_for(unsigned char * data, std::size_t size, long long timeout_us, std::size_t & len) { return -2; }
    /* read_for() returns 0 now (another thread changed the time outs) */
    virtual void wake(void) { }
    virtual bool has_read_for(void) const { return false; }
    /* #32: the time of one byte on the line [us] (0: not known, such as I2C and SPI) */
    virtual double byte_time(void) const { return 0; }
    /* the receiver thread: SCHED_FIFO (Linux) / time critical (Windows); cpu >= 0: on that CPU only.
       false if it could not be done (Linux: no root and no rtprio, or no such CPU) */
    static bool setHiPriorityThread(int cpu = -1);
};


class Core
{
public:
    virtual ~Core(void) { }
    virtual void gets(std::string & str) = 0;
    /* key mode: on, gets() gives the keys as they are typed (no echo, no Enter; the cursor keys as
       escape sequences); off, a line again. false if the input is not a terminal / console. */
    virtual bool rawkey(bool on) { return false; }
    /* size of the terminal / console window; false if the output is not one */
    virtual bool term_size(int & rows, int & cols) { return false; }
    static Core * createObject(void);
};


#endif
