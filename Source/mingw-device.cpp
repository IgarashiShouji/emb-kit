/**
 * embkit
 *
 * @file    mingw-device.cpp
 * @brief   GPIO, I2C and SPI on Windows: not supported (opening one throws)
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 */

#include "device.hpp"

#include <stdexcept>

namespace device
{

namespace
{
    [[noreturn]] void not_supported(const std::string & kind)
    {
        throw std::runtime_error(kind + " is not supported on Windows (use ekit on Linux / Raspberry Pi)");
    }
}

std::vector<GpioChipInfo> GpioChip::chips(void)                              { return {}; }
std::string GpioChip::header_chip(void)                                      { return ""; }
GpioChip::GpioChip(const std::string & chip) : fd(-1)                       { not_supported("GPIO"); }
GpioChip::~GpioChip(void)                                                    { }
void GpioChip::close(void)                                                   { }
void GpioChip::set(unsigned pin, int value)                                  { not_supported("GPIO"); }
int  GpioChip::get(unsigned pin)                                             { not_supported("GPIO"); }
void GpioChip::input(unsigned pin, const std::string & bias)                 { not_supported("GPIO"); }
bool GpioChip::wait(unsigned pin, const std::string & edge, int timeout_ms, GpioEvent & event, const std::string & bias) { not_supported("GPIO"); }
void GpioChip::release(unsigned pin)                                         { }

I2cBus::I2cBus(const std::string & bus) : fd(-1)                             { not_supported("I2C"); }
I2cBus::~I2cBus(void)                                                        { }
void  I2cBus::close(void)                                                    { }
void  I2cBus::transfer(int address, std::vector<I2cMessage> & msgs)          { not_supported("I2C"); }
void  I2cBus::write(int address, const Bytes & data)                         { not_supported("I2C"); }
Bytes I2cBus::read(int address, size_t size)                                 { not_supported("I2C"); }
Bytes I2cBus::write_read(int address, const Bytes & data, size_t size)       { not_supported("I2C"); }
bool  I2cBus::probe(int address)                                             { not_supported("I2C"); }
std::vector<int> I2cBus::scan(int first, int last)                           { not_supported("I2C"); }

SpiDev::SpiDev(const std::string & dev_, uint32_t speed, int mode, int bits_)
  : fd(-1), hz(speed), spi_mode(mode), bits(bits_)                           { not_supported("SPI"); }
SpiDev::~SpiDev(void)                                                        { }
void  SpiDev::close(void)                                                    { }
Bytes SpiDev::transfer(const Bytes & data)                                   { not_supported("SPI"); }
Bytes SpiDev::write_read(const Bytes & data, size_t size)                    { not_supported("SPI"); }

} /* namespace device */
