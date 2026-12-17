/**
 * embkit
 *
 * @file    device-port.cpp
 * @brief   I2C and SPI as ports of mon / send / Smon ("a serial port that answers what is sent")
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 *   i2c:BUS,ADDRESS[,r=N]          send: write the data (r=N: then read N bytes after a repeated start)
 *   spi:DEVICE[,HZ][,modeN][,r=N]  send: full duplex transfer (r=N: write, then read N bytes, CS kept)
 *
 * The data received goes to a queue that read() waits for: the receiver thread of SerialMonitor
 * sees it as data received just after the send. RTS is not used.
 */

#include "embkit.hpp"
#include "device.hpp"
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>

namespace
{

/* "r=16" -> 16; false if it is not r=N */
bool read_size(const std::string & arg, size_t & size)
{
    if((arg.size() < 3) || (0 != arg.compare(0, 2, "r=")) || (std::string::npos != arg.find_first_not_of("0123456789", 2))) { return false; }
    size = static_cast<size_t>(std::stoul(arg.substr(2)));
    return true;
}

class DevicePort : public SerialControl
{
protected:
    std::mutex              mtx;
    std::condition_variable cond;
    std::deque<uint8_t>     rx;
    bool                    closed;
    std::string             name;

    virtual device::Bytes transfer(const device::Bytes & data) = 0;
    virtual void close_device(void) = 0;

public:
    explicit DevicePort(const std::string & name_) : closed(false), name(name_) { }

    std::size_t read(unsigned char * data, std::size_t size) override
    {
        std::unique_lock<std::mutex> lock(mtx);
        cond.wait(lock, [&] { return closed || !rx.empty(); });
        size_t len = 0;
        while((len < size) && !rx.empty()) { data[len ++] = rx.front(); rx.pop_front(); }
        return len;     /* 0: closed */
    }

    std::size_t send(unsigned char * data, std::size_t size) override
    {
        device::Bytes out(data, data + size);
        device::Bytes in;
        try
        {
            in = transfer(out);
        }
        catch(const std::exception & exp)
        {
            std::cerr << name << ": " << exp.what() << std::endl;    /* SerialMonitor::send ignores exceptions */
            return 0;
        }
        if(!in.empty())
        {
            std::lock_guard<std::mutex> lock(mtx);
            rx.insert(rx.end(), in.begin(), in.end());
            cond.notify_all();
        }
        return size;
    }

    bool rts_status(void) const override { return false; }
    void setRTS(bool rts) override { }

    void close(void) override
    {
        std::lock_guard<std::mutex> lock(mtx);
        if(!closed)
        {
            closed = true;
            close_device();
            cond.notify_all();
        }
    }
};

class I2cPort : public DevicePort
{
    std::unique_ptr<device::I2cBus> bus;
    int                             address;
    size_t                          rsize;
protected:
    device::Bytes transfer(const device::Bytes & data) override
    {
        if(0 == rsize) { bus->write(address, data); return {}; }
        return bus->write_read(address, data, rsize);
    }
    void close_device(void) override { bus->close(); }
public:
    I2cPort(const std::string & spec, const std::vector<std::string> & opts) : DevicePort("i2c:" + spec), address(-1), rsize(0)
    {
        std::string path;
        device::I2cBus::parse(spec, path, address);
        if(address < 0) { throw std::invalid_argument("i2c:BUS,ADDRESS[,r=N]: no address: i2c:" + spec); }
        for(auto & opt : opts)
        {
            if(!read_size(opt, rsize)) { throw std::invalid_argument("i2c:BUS,ADDRESS[,r=N]: " + opt); }
        }
        bus.reset(new device::I2cBus(path));
    }
};

class SpiPort : public DevicePort
{
    std::unique_ptr<device::SpiDev> spi;
    size_t                          rsize;
protected:
    device::Bytes transfer(const device::Bytes & data) override
    {
        if(0 == rsize) { return spi->transfer(data); }
        return spi->write_read(data, rsize);
    }
    void close_device(void) override { spi->close(); }
public:
    SpiPort(const std::string & spec, const std::vector<std::string> & opts) : DevicePort("spi:" + spec), rsize(0)
    {
        std::string path;
        uint32_t speed = 1000000;
        int mode = 0;
        device::SpiDev::parse(spec, path, speed, mode);
        for(auto & opt : opts)
        {
            if(!read_size(opt, rsize)) { throw std::invalid_argument("spi:DEVICE[,HZ][,modeN][,r=N]: " + opt); }
        }
        spi.reset(new device::SpiDev(path, speed, mode));
    }
};

}   /* namespace */

bool device_port_name(const std::string & name)
{
    return (0 == name.compare(0, 4, "i2c:")) || (0 == name.compare(0, 4, "spi:"));
}

/* name: "i2c:1" or "spi:0.0"; args: the rest of the port string ("0x50", "r=16", "1M", "mode3") */
SerialControl * device_port_open(const std::string & name, const std::list<std::string> & args)
{
    std::string spec = name.substr(4);
    std::vector<std::string> opts;
    for(auto & arg : args)
    {
        if(0 == arg.compare(0, 2, "r=")) { opts.push_back(arg); }
        else                             { spec += "," + arg;   }
    }
    if(0 == name.compare(0, 4, "i2c:")) { return new I2cPort(spec, opts); }
    return new SpiPort(spec, opts);
}
