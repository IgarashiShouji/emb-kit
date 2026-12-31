/**
 * Serial Control Class on Windows (Win32 API)
 *
 * @file    mingw-SerialControl.cpp
 * @brief   Serial Control Class
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "SerialControl.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <regex>
#include <stdexcept>
#include <string>
#include <thread>
#include <stdio.h>
#include <windows.h>
#include <iostream>

using namespace std;

/**
 * Serial port with overlapped I/O.
 * read() waits in one thread while send() is called from another thread,
 * so the handle is opened with FILE_FLAG_OVERLAPPED (same as boost::asio).
 */
class SerialControlWin : public SerialControl
{
private:
    enum RtsCtrl
    {
        set_RTS   = 3,
        clear_RTS = 4,
    };
protected:
    struct Profile profile;
    bool rts;
    unsigned char bit_num;
    std::atomic<HANDLE> handle;

public:
    SerialControlWin(const char * name, struct Profile & prof);
    virtual ~SerialControlWin(void);
    virtual std::size_t read(unsigned char * data, std::size_t size);
    virtual std::size_t send(unsigned char * data, std::size_t size);
    virtual bool rts_status(void) const;
    virtual double byte_time(void) const { return bit_num * 1000000.0 / profile.baud; }
    virtual void setRTS(bool rts);
    virtual void close(void);

protected:
    static std::runtime_error error(const std::string & msg, DWORD code);
    static std::size_t transfer(HANDLE h, bool is_read, unsigned char * data, std::size_t size, DWORD timeout_ms = INFINITE);
};

std::runtime_error SerialControlWin::error(const std::string & msg, DWORD code)
{
    /* the system text is in the user's language: make it UTF-8 for mruby */
    wchar_t wtext[256] = {0};
    char text[768] = {0};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, wtext, 256, nullptr);
    WideCharToMultiByte(CP_UTF8, 0, wtext, -1, text, sizeof(text) - 1, nullptr, nullptr);
    std::string str(text);
    while((0 < str.size()) && (('\r' == str.back()) || ('\n' == str.back()))) { str.pop_back(); }
    return std::runtime_error(msg + ": " + str);
}

SerialControlWin::SerialControlWin(const char * name, struct Profile & prof)
  : profile(prof), rts(true), bit_num(1 + 8), handle(INVALID_HANDLE_VALUE)
{
    bit_num += profile.stop;
    bit_num += (profile.parity != none ? 1 : 0);
    if(0 == profile.baud)
    {
        throw std::invalid_argument(std::string("baud rate is 0: ") + name);
    }

    /* COM10 and above need the "\\.\" prefix */
    std::string path(name);
    if(std::regex_match(path, std::regex("COM[0-9]+", std::regex::icase)))
    {
        path = "\\\\.\\" + path;
    }
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if(INVALID_HANDLE_VALUE == h)
    {
        throw error(std::string("open: ") + name, GetLastError());
    }

    /* same settings as boost::asio::serial_port */
    DCB dcb;
    std::memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(DCB);
    if(!GetCommState(h, &dcb))
    {
        auto code = GetLastError();
        CloseHandle(h);
        throw error("GetCommState", code);
    }
    dcb.fBinary           = TRUE;
    dcb.fNull             = FALSE;
    dcb.fAbortOnError     = FALSE;
    dcb.BaudRate          = profile.baud;
    dcb.ByteSize          = 8;
    dcb.fOutxCtsFlow      = FALSE;      /* flow control: none */
    dcb.fOutxDsrFlow      = FALSE;
    dcb.fTXContinueOnXoff = TRUE;
    dcb.fDtrControl       = DTR_CONTROL_ENABLE;
    dcb.fDsrSensitivity   = FALSE;
    dcb.fOutX             = FALSE;
    dcb.fInX              = FALSE;
    dcb.fRtsControl       = RTS_CONTROL_ENABLE;
    switch(profile.parity)
    {
        case odd:   dcb.fParity = TRUE;  dcb.Parity = ODDPARITY;  break;
        case even:  dcb.fParity = TRUE;  dcb.Parity = EVENPARITY; break;
        case none:
        default:    dcb.fParity = FALSE; dcb.Parity = NOPARITY;   break;
    }
    dcb.StopBits = (two == profile.stop ? TWOSTOPBITS : ONESTOPBIT);
    if(!SetCommState(h, &dcb))
    {
        auto code = GetLastError();
        CloseHandle(h);
        throw error(std::string("SetCommState: ") + name, code);
    }

    /* read returns when at least 1 byte is received and the line is idle for 1 ms */
    COMMTIMEOUTS timeouts;
    timeouts.ReadIntervalTimeout         = 1;
    timeouts.ReadTotalTimeoutMultiplier  = 0;
    timeouts.ReadTotalTimeoutConstant    = 0;
    timeouts.WriteTotalTimeoutMultiplier = 0;
    timeouts.WriteTotalTimeoutConstant   = 0;
    if(!SetCommTimeouts(h, &timeouts))
    {
        auto code = GetLastError();
        CloseHandle(h);
        throw error(std::string("SetCommTimeouts: ") + name, code);
    }
    handle.store(h);
    setRTS(false);
}

SerialControlWin::~SerialControlWin(void)
{
    close();
}

/**
 * overlapped ReadFile / WriteFile and wait for completion
 *
 * timeout_ms: the longest wait (#25). A write to a port that does not take the data (com0com with
 * the paired port closed, a flow control that never lets it go) would wait for ever: it is
 * canceled (CancelIo: the I/O of this thread, on XP too) and the bytes written are returned.
 */
std::size_t SerialControlWin::transfer(HANDLE h, bool is_read, unsigned char * data, std::size_t size, DWORD timeout_ms)
{
    OVERLAPPED ov;
    std::memset(&ov, 0, sizeof(ov));
    ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if(nullptr == ov.hEvent)
    {
        return 0;
    }
    DWORD len = 0;
    BOOL  ok  = (is_read ? ReadFile(h, data, static_cast<DWORD>(size), &len, &ov)
                         : WriteFile(h, data, static_cast<DWORD>(size), &len, &ov));
    if(!ok)
    {
        len = 0;
        if(ERROR_IO_PENDING == GetLastError())
        {   /* PurgeComm() in close() aborts the wait */
            if((INFINITE != timeout_ms) && (WAIT_TIMEOUT == WaitForSingleObject(ov.hEvent, timeout_ms)))
            {
                CancelIo(h);
            }
            if(!GetOverlappedResult(h, &ov, &len, TRUE))
            {   /* canceled: len is what was done before (ERROR_OPERATION_ABORTED) */
                if(ERROR_OPERATION_ABORTED != GetLastError()) { len = 0; }
            }
        }
    }
    CloseHandle(ov.hEvent);
    return static_cast<std::size_t>(len);
}

std::size_t SerialControlWin::read(unsigned char * data, std::size_t size)
{
    HANDLE h = handle.load();
    if(INVALID_HANDLE_VALUE == h)
    {
        return 0;
    }
    return transfer(h, true, data, size);
}

std::size_t SerialControlWin::send(unsigned char * data, std::size_t size)
{
    size_t wr_size = 0;
    HANDLE h = handle.load();
    if(INVALID_HANDLE_VALUE != h)
    {
        setRTS(true);
        unsigned int send_time = (((bit_num * 1000000) / profile.baud) * size) + ((2 * 100000) / profile.baud);
        /* #25: twice the time on the line and 1 s more, then the write is canceled */
        DWORD limit_ms = static_cast<DWORD>((2ULL * send_time) / 1000 + 1000);
        auto begin = std::chrono::steady_clock::now();
        while(wr_size < size)
        {
            auto len = transfer(h, false, &(data[wr_size]), size - wr_size, limit_ms);
            if(0 == len) { break; }
            wr_size += len;
            if(wr_size < size) { break; }   /* canceled */
        }
        /* RTS stays on until the data is on the line. A driver that takes the data at once (a UART):
           the whole time; one that completes the write at the speed of the line (com0com with
           EmuBR=yes): only what is left (#25: it waited twice the time, and a 1024 byte block at
           1200 bps took 17 s, more than the 10 s time out of the XMODEM receiver) */
        auto spent = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - begin).count();
        if(spent < static_cast<long long>(send_time))
        {
            std::this_thread::sleep_for(std::chrono::microseconds(send_time - spent));
        }
        setRTS(false);
    }
    return wr_size;
}

bool SerialControlWin::rts_status(void) const
{
    return rts;
}

void SerialControlWin::setRTS(bool rts)
{
    if(profile.rtsctrl)
    {
        HANDLE h = handle.load();
        if(INVALID_HANDLE_VALUE != h)
        {
            if(rts)
            {
                if(!this->rts)
                {   /* RTS: false -> true */
                    EscapeCommFunction(h, set_RTS);
                }
            }
            else
            {
                if(this->rts)
                {   /* RTS: true -> false */
                    EscapeCommFunction(h, clear_RTS);
                }
            }
        }
    }
    this->rts = rts;
}

void SerialControlWin::close(void)
{
    HANDLE h = handle.exchange(INVALID_HANDLE_VALUE);
    if(INVALID_HANDLE_VALUE != h)
    {
        SetCommMask(h, EV_ERR);
        PurgeComm(h, PURGE_TXABORT | PURGE_RXABORT | PURGE_TXCLEAR | PURGE_RXCLEAR);
        CloseHandle(h);
    }
}


SerialControl * SerialControl::createObject(const std::string & name, SerialControl::Profile & profile)
{
    return new SerialControlWin(name.c_str(), profile);
}
