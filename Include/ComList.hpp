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

/**
 * #23: the lines of a port list with a mark in front: "*" for a port in use, " " for the others.
 * Linux: the processes that have the device open (/proc/PID/fd) are added after the line:
 * "(ekit 1234)"; the processes of other users are seen only by root. i2c:N and spi:B.C are
 * /dev/i2c-N and /dev/spidevB.C. Windows: the port is opened for a moment without sharing; it is
 * in use if that is denied.
 */
std::list<std::string> mark_open_ports(const std::list<std::string> & list);


#endif
