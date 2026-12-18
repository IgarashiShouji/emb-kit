/**
 * embkit
 *
 * @file    device.hpp
 * @brief   GPIO, I2C and SPI of Linux (Raspberry Pi): GpioChip, I2cBus, SpiDev
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * The kernel interfaces are used directly (no library):
 *   GPIO  /dev/gpiochipN    GPIO character device, uAPI v2
 *   I2C   /dev/i2c-N        i2c-dev, I2C_RDWR
 *   SPI   /dev/spidevB.C    spidev, SPI_IOC_MESSAGE
 * Source/linux-device.cpp has them; on Windows (Source/mingw-device.cpp) opening one throws.
 */

#ifndef DEVICE_HPP_
#define DEVICE_HPP_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace device
{

using Bytes = std::vector<uint8_t>;

/* "0102 0a" -> { 0x01, 0x02, 0x0A }: characters that are not hex digits are skipped */
Bytes   from_hex(const std::string & hex);
/* { 0x01, 0x0A } -> "010A" */
std::string to_hex(const Bytes & data);
/* "0x50", "80", "50h" -> 80 */
long    to_number(const std::string & str);

/* ------------------------------------------------------------------ GPIO */
struct GpioChipInfo
{
    std::string path;       /* /dev/gpiochip4 */
    std::string name;       /* gpiochip4 */
    std::string label;      /* pinctrl-rp1 */
    unsigned    lines;
};

struct GpioEvent
{
    unsigned    pin;
    bool        rising;     /* false: falling */
    uint64_t    time_ns;    /* CLOCK_MONOTONIC */
};

class GpioChip
{
public:
    /* the chips of the system */
    static std::vector<GpioChipInfo> chips(void);
    /* the chip of the 40 pin header: pinctrl-rp1 (Pi 5), pinctrl-bcm2711 (Pi 4), pinctrl-bcm2835 (Pi 3 and before),
     * else gpiochip0 */
    static std::string header_chip(void);
    /* "" (the header chip), "4", "gpiochip4" or "/dev/gpiochip4" -> the path */
    static std::string chip_path(const std::string & chip);

    explicit GpioChip(const std::string & chip = "");
    ~GpioChip(void);
    GpioChip(const GpioChip &) = delete;
    GpioChip & operator = (const GpioChip &) = delete;

    const std::string & path(void) const { return dev; }
    void close(void);
    /* an output with the value; the first call makes the pin an output */
    void set(unsigned pin, int value);
    /* the value of the pin: an output gives the value it drives; a pin not used yet becomes an input */
    int  get(unsigned pin);
    /* an input; bias: "" (as it is), "up", "down" or "off" */
    void input(unsigned pin, const std::string & bias = "");
    /* wait for an edge ("rising", "falling" or "both"); timeout_ms < 0: no time out.
     * The pin keeps watching the edge until another use of it, so the edges between two calls are not lost.
     * false: time out */
    bool wait(unsigned pin, const std::string & edge, int timeout_ms, GpioEvent & event, const std::string & bias = "");
    /* give the pin back to the system (the pin stays as it is) */
    void release(unsigned pin);

private:
    struct Line { int fd; uint64_t flags; };
    std::string                 dev;
    int                         fd;
    std::map<unsigned, Line>    lines;
    Line & request(unsigned pin, uint64_t flags, int value);
};

/* ------------------------------------------------------------------ I2C */
/* a message of a transaction: write data, or read size bytes */
struct I2cMessage
{
    bool    read;
    Bytes   data;       /* write: the data; read: the data read */
    size_t  size;       /* read: the size */
};

class I2cBus
{
public:
    /* "1", "i2c-1" or "/dev/i2c-1" -> the path */
    static std::string bus_path(const std::string & bus);
    /* "/dev/i2c-1,0x50" -> path and address (-1: no address) */
    static void parse(const std::string & spec, std::string & path, int & address);

    explicit I2cBus(const std::string & bus);
    ~I2cBus(void);
    I2cBus(const I2cBus &) = delete;
    I2cBus & operator = (const I2cBus &) = delete;

    const std::string & path(void) const { return dev; }
    void  close(void);
    /* the messages in one transaction: a repeated start between them, one stop at the end */
    void  transfer(int address, std::vector<I2cMessage> & msgs);
    void  write(int address, const Bytes & data);
    Bytes read(int address, size_t size);
    /* write data, then read size bytes after a repeated start (e.g. a register address, then its data) */
    Bytes write_read(int address, const Bytes & data, size_t size);
    /* true if the device answers (ACK) to a read of 1 byte */
    bool  probe(int address);
    /* the addresses that answer, 0x08 to 0x77 */
    std::vector<int> scan(int first = 0x08, int last = 0x77);

private:
    std::string dev;
    int         fd;
};

/* ------------------------------------------------------------------ SPI */
class SpiDev
{
public:
    /* "0.0", "spidev0.0" or "/dev/spidev0.0" -> the path */
    static std::string dev_path(const std::string & dev);
    /* "/dev/spidev0.0,1000000,mode0" -> path, speed and mode (unchanged when not given) */
    static void parse(const std::string & spec, std::string & path, uint32_t & speed, int & mode);
    /* "1000000", "500k", "1M" -> speed [Hz] */
    static bool parse_speed(const std::string & text, uint32_t & speed);

    SpiDev(const std::string & dev, uint32_t speed = 1000000, int mode = 0, int bits = 8);
    ~SpiDev(void);
    SpiDev(const SpiDev &) = delete;
    SpiDev & operator = (const SpiDev &) = delete;

    const std::string & path(void) const { return dev; }
    uint32_t speed(void) const { return hz; }
    int      mode(void) const  { return spi_mode; }
    void  close(void);
    /* full duplex: send data and give the data received at the same time */
    Bytes transfer(const Bytes & data);
    /* send data, then read size bytes (0x00 sent) with the chip select kept active */
    Bytes write_read(const Bytes & data, size_t size);

private:
    std::string dev;
    int         fd;
    uint32_t    hz;
    int         spi_mode;
    int         bits;
};

} /* namespace device */

#endif /* DEVICE_HPP_ */
