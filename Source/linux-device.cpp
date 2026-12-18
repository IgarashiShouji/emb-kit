/**
 * embkit
 *
 * @file    linux-device.cpp
 * @brief   GPIO, I2C and SPI of Linux (Raspberry Pi): GpioChip, I2cBus, SpiDev
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 */

#include "device.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>

#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <linux/spi/spidev.h>

namespace device
{

namespace
{
    std::string error_text(const std::string & head)
    {
        return head + ": " + std::strerror(errno);
    }

    int open_device(const std::string & kind, const std::string & path)
    {
        int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
        if(fd < 0) { throw std::runtime_error(error_text(kind + ": open: " + path)); }
        return fd;
    }
}

/* ======================================================================== GPIO */
std::vector<GpioChipInfo> GpioChip::chips(void)
{
    std::vector<GpioChipInfo> list;
    std::error_code ec;
    for(auto & entry : std::filesystem::directory_iterator("/dev", ec))
    {
        auto name = entry.path().filename().string();
        if(0 != name.rfind("gpiochip", 0)) { continue; }
        int fd = ::open(entry.path().c_str(), O_RDONLY | O_CLOEXEC);
        if(fd < 0) { continue; }
        struct gpiochip_info info;
        std::memset(&info, 0, sizeof(info));
        if(0 <= ioctl(fd, GPIO_GET_CHIPINFO_IOCTL, &info))
        {
            list.push_back({ entry.path().string(), info.name, info.label, info.lines });
        }
        ::close(fd);
    }
    /* gpiochip2 before gpiochip10 */
    std::sort(list.begin(), list.end(), [](const GpioChipInfo & a, const GpioChipInfo & b)
    {
        return (a.name.size() != b.name.size()) ? (a.name.size() < b.name.size()) : (a.name < b.name);
    });
    return list;
}

std::string GpioChip::header_chip(void)
{
    auto list = chips();
    for(auto label : { "pinctrl-rp1", "pinctrl-bcm2711", "pinctrl-bcm2835" })
    {
        for(auto & chip : list) { if(chip.label == label) { return chip.path; } }
    }
    return "/dev/gpiochip0";
}

GpioChip::GpioChip(const std::string & chip)
  : dev(chip_path(chip)), fd(-1)
{
    fd = open_device("gpio", dev);
}

GpioChip::~GpioChip(void)
{
    close();
}

void GpioChip::close(void)
{
    for(auto & line : lines) { ::close(line.second.fd); }
    lines.clear();
    if(0 <= fd) { ::close(fd); fd = -1; }
}

GpioChip::Line & GpioChip::request(unsigned pin, uint64_t flags, int value)
{
    if(fd < 0) { throw std::runtime_error("gpio: closed: " + dev); }
    auto it = lines.find(pin);
    if(it != lines.end())
    {
        if(it->second.flags == flags) { return it->second; }
        ::close(it->second.fd);
        lines.erase(it);
    }
    struct gpio_v2_line_request req;
    std::memset(&req, 0, sizeof(req));
    req.offsets[0] = pin;
    req.num_lines  = 1;
    std::strncpy(req.consumer, "ekit", sizeof(req.consumer) - 1);
    req.config.flags = flags;
    if(0 != (flags & GPIO_V2_LINE_FLAG_OUTPUT))
    {
        req.config.num_attrs              = 1;
        req.config.attrs[0].mask          = 1;
        req.config.attrs[0].attr.id       = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
        req.config.attrs[0].attr.values   = (value ? 1 : 0);
    }
    if(ioctl(fd, GPIO_V2_GET_LINE_IOCTL, &req) < 0)
    {
        throw std::runtime_error(error_text("gpio: " + dev + " pin " + std::to_string(pin)));
    }
    return (lines[pin] = { req.fd, flags });
}

namespace
{
    uint64_t bias_flags(const std::string & bias)
    {
        if(bias.empty())    { return 0; }
        if("up"   == bias)  { return GPIO_V2_LINE_FLAG_BIAS_PULL_UP; }
        if("down" == bias)  { return GPIO_V2_LINE_FLAG_BIAS_PULL_DOWN; }
        if("off"  == bias)  { return GPIO_V2_LINE_FLAG_BIAS_DISABLED; }
        throw std::invalid_argument("gpio: bias is up, down or off: " + bias);
    }
    uint64_t edge_flags(const std::string & edge)
    {
        if("rising"  == edge) { return GPIO_V2_LINE_FLAG_EDGE_RISING; }
        if("falling" == edge) { return GPIO_V2_LINE_FLAG_EDGE_FALLING; }
        if("both"    == edge) { return GPIO_V2_LINE_FLAG_EDGE_RISING | GPIO_V2_LINE_FLAG_EDGE_FALLING; }
        throw std::invalid_argument("gpio: edge is rising, falling or both: " + edge);
    }
}

void GpioChip::set(unsigned pin, int value)
{
    auto it = lines.find(pin);
    bool is_output = ((it != lines.end()) && (GPIO_V2_LINE_FLAG_OUTPUT == it->second.flags));
    auto & line = request(pin, GPIO_V2_LINE_FLAG_OUTPUT, value);
    if(is_output)
    {
        struct gpio_v2_line_values vals = { (value ? 1ULL : 0ULL), 1 };
        if(ioctl(line.fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &vals) < 0)
        {
            throw std::runtime_error(error_text("gpio: " + dev + " pin " + std::to_string(pin)));
        }
    }
}

int GpioChip::get(unsigned pin)
{
    auto it = lines.find(pin);
    Line & line = ((it != lines.end()) ? it->second : request(pin, GPIO_V2_LINE_FLAG_INPUT, 0));
    struct gpio_v2_line_values vals = { 0, 1 };
    if(ioctl(line.fd, GPIO_V2_LINE_GET_VALUES_IOCTL, &vals) < 0)
    {
        throw std::runtime_error(error_text("gpio: " + dev + " pin " + std::to_string(pin)));
    }
    return static_cast<int>(vals.bits & 1);
}

void GpioChip::input(unsigned pin, const std::string & bias)
{
    request(pin, GPIO_V2_LINE_FLAG_INPUT | bias_flags(bias), 0);
}

bool GpioChip::wait(unsigned pin, const std::string & edge, int timeout_ms, GpioEvent & event, const std::string & bias)
{
    uint64_t flags = GPIO_V2_LINE_FLAG_INPUT | edge_flags(edge) | bias_flags(bias);
    auto it = lines.find(pin);
    bool fresh = ((it == lines.end()) || (it->second.flags != flags));
    auto & line = request(pin, flags, 0);
    struct pollfd pfd = { line.fd, POLLIN, 0 };
    if(fresh)
    {
        /* a new edge request may report an edge that did not happen (Pi 5 RP1, "both"):
           drop the events of the first 1 ms */
        struct gpio_v2_line_event drop;
        while(0 < poll(&pfd, 1, 1)) { if(::read(line.fd, &drop, sizeof(drop)) <= 0) { break; } }
    }
    int ret;
    do { ret = poll(&pfd, 1, timeout_ms); } while((ret < 0) && (EINTR == errno));
    if(ret < 0)  { throw std::runtime_error(error_text("gpio: " + dev + " pin " + std::to_string(pin))); }
    if(ret == 0) { return false; }
    struct gpio_v2_line_event ev;
    if(::read(line.fd, &ev, sizeof(ev)) != static_cast<ssize_t>(sizeof(ev)))
    {
        throw std::runtime_error(error_text("gpio: " + dev + " pin " + std::to_string(pin)));
    }
    event.pin     = pin;
    event.rising  = (GPIO_V2_LINE_EVENT_RISING_EDGE == ev.id);
    event.time_ns = ev.timestamp_ns;
    return true;
}

void GpioChip::release(unsigned pin)
{
    auto it = lines.find(pin);
    if(it != lines.end())
    {
        ::close(it->second.fd);
        lines.erase(it);
    }
}

/* ======================================================================== I2C */
I2cBus::I2cBus(const std::string & bus)
  : dev(bus_path(bus)), fd(-1)
{
    fd = open_device("i2c", dev);
}

I2cBus::~I2cBus(void)
{
    close();
}

void I2cBus::close(void)
{
    if(0 <= fd) { ::close(fd); fd = -1; }
}

namespace
{
    int i2c_rdwr(int fd, int address, std::vector<I2cMessage> & msgs)
    {
        std::vector<struct i2c_msg> list(msgs.size());
        for(size_t idx = 0; idx < msgs.size(); idx ++)
        {
            auto & msg = msgs[idx];
            if(msg.read) { msg.data.assign(msg.size, 0); }
            list[idx].addr  = static_cast<__u16>(address);
            list[idx].flags = (msg.read ? I2C_M_RD : 0);
            list[idx].len   = static_cast<__u16>(msg.data.size());
            list[idx].buf   = msg.data.data();
        }
        struct i2c_rdwr_ioctl_data data = { list.data(), static_cast<__u32>(list.size()) };
        return ioctl(fd, I2C_RDWR, &data);
    }
}

void I2cBus::transfer(int address, std::vector<I2cMessage> & msgs)
{
    if(fd < 0) { throw std::runtime_error("i2c: closed: " + dev); }
    if((address < 0) || (0x7F < address)) { throw std::invalid_argument("i2c: address is 0x00 to 0x7F: " + std::to_string(address)); }
    if(msgs.empty()) { return; }
    if(I2C_RDWR_IOCTL_MAX_MSGS < msgs.size()) { throw std::invalid_argument("i2c: too many messages in one transaction"); }
    if(i2c_rdwr(fd, address, msgs) < 0)
    {
        char head[32];
        std::snprintf(head, sizeof(head), " address 0x%02X", address);
        throw std::runtime_error(error_text("i2c: " + dev + head));
    }
}

void I2cBus::write(int address, const Bytes & data)
{
    std::vector<I2cMessage> msgs = { { false, data, 0 } };
    transfer(address, msgs);
}

Bytes I2cBus::read(int address, size_t size)
{
    std::vector<I2cMessage> msgs = { { true, {}, size } };
    transfer(address, msgs);
    return msgs[0].data;
}

Bytes I2cBus::write_read(int address, const Bytes & data, size_t size)
{
    std::vector<I2cMessage> msgs = { { false, data, 0 }, { true, {}, size } };
    transfer(address, msgs);
    return msgs[1].data;
}

bool I2cBus::probe(int address)
{
    if(fd < 0) { throw std::runtime_error("i2c: closed: " + dev); }
    std::vector<I2cMessage> msgs = { { true, {}, 1 } };
    return (0 <= i2c_rdwr(fd, address, msgs));
}

std::vector<int> I2cBus::scan(int first, int last)
{
    std::vector<int> list;
    for(int address = first; address <= last; address ++)
    {
        if(probe(address)) { list.push_back(address); }
    }
    return list;
}

/* ======================================================================== SPI */
SpiDev::SpiDev(const std::string & dev_, uint32_t speed, int mode, int bits_)
  : dev(dev_path(dev_)), fd(-1), hz(speed), spi_mode(mode), bits(bits_)
{
    if((mode < 0) || (3 < mode)) { throw std::invalid_argument("spi: mode is 0 to 3: " + std::to_string(mode)); }
    fd = open_device("spi", dev);
    uint8_t m = static_cast<uint8_t>(mode);
    uint8_t b = static_cast<uint8_t>(bits);
    if((ioctl(fd, SPI_IOC_WR_MODE, &m) < 0) || (ioctl(fd, SPI_IOC_WR_BITS_PER_WORD, &b) < 0) || (ioctl(fd, SPI_IOC_WR_MAX_SPEED_HZ, &hz) < 0))
    {
        auto msg = error_text("spi: " + dev);
        close();
        throw std::runtime_error(msg);
    }
}

SpiDev::~SpiDev(void)
{
    close();
}

void SpiDev::close(void)
{
    if(0 <= fd) { ::close(fd); fd = -1; }
}

Bytes SpiDev::transfer(const Bytes & data)
{
    if(fd < 0) { throw std::runtime_error("spi: closed: " + dev); }
    Bytes rx(data.size(), 0);
    if(data.empty()) { return rx; }
    struct spi_ioc_transfer tr;
    std::memset(&tr, 0, sizeof(tr));
    tr.tx_buf        = reinterpret_cast<uintptr_t>(data.data());
    tr.rx_buf        = reinterpret_cast<uintptr_t>(rx.data());
    tr.len           = static_cast<__u32>(data.size());
    tr.speed_hz      = hz;
    tr.bits_per_word = static_cast<__u8>(bits);
    if(ioctl(fd, SPI_IOC_MESSAGE(1), &tr) < 0) { throw std::runtime_error(error_text("spi: " + dev)); }
    return rx;
}

Bytes SpiDev::write_read(const Bytes & data, size_t size)
{
    if(fd < 0) { throw std::runtime_error("spi: closed: " + dev); }
    Bytes rx(size, 0);
    struct spi_ioc_transfer tr[2];
    std::memset(tr, 0, sizeof(tr));
    unsigned count = 0;
    if(!data.empty())
    {
        tr[count].tx_buf        = reinterpret_cast<uintptr_t>(data.data());
        tr[count].len           = static_cast<__u32>(data.size());
        tr[count].speed_hz      = hz;
        tr[count].bits_per_word = static_cast<__u8>(bits);
        count ++;
    }
    if(0 < size)
    {
        tr[count].rx_buf        = reinterpret_cast<uintptr_t>(rx.data());
        tr[count].len           = static_cast<__u32>(size);
        tr[count].speed_hz      = hz;
        tr[count].bits_per_word = static_cast<__u8>(bits);
        count ++;
    }
    if((0 < count) && (ioctl(fd, SPI_IOC_MESSAGE(count), tr) < 0)) { throw std::runtime_error(error_text("spi: " + dev)); }
    return rx;
}

} /* namespace device */
