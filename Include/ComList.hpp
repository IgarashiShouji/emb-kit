/**
 * Print COM list on microsoft windows
 *
 * @file    ComList.hpp
 * @brief   get COM list on Microsoft Windows
 * @author  Shouji, Igarashi
 *
 * (c) 2019 Shouji, Igarashi.
 *
 * @see string
 * @see vector
 */

#ifndef __COM_LIST_HPP__
#define __COM_LIST_HPP__

#include <string>
#include <list>

/**
 * get COM list on Microsoft Windows
 */
class ComList
{
private:
    std::list<std::string> list;
public:
    ComList(void);
    virtual ~ComList(void);
    std::list<std::string> & ref();
};

/**
 * I2C buses ("i2c:1: NAME", NAME from /sys/class/i2c-dev/i2c-1/name) and SPI devices ("spi:0.0")
 * as ports of mon / send, in natural order (Linux; empty on Windows). Only /sys is read: the
 * buses and devices are not opened.
 */
std::list<std::string> i2c_port_list(void);
std::list<std::string> spi_port_list(void);


#endif
