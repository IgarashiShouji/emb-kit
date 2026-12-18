/**
 * embkit
 *
 * @file    bin2format.hpp
 * @brief   bin2format of MyUtilities as ekit sub commands: conv, bin, csv, hex2bin
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 */

#ifndef EMBKIT_BIN2FORMAT_HPP_
#define EMBKIT_BIN2FORMAT_HPP_

#include <istream>
#include <string>
#include <vector>

namespace b2f
{
/* conv: each line of the input is hex data; print it as values in the formats of args
   (args: FORMAT, /REGEX/, s/REGEX/TEXT/, p/REGEX/TEXT/, /REGEX/:FORMAT) */
void conv(const std::vector<std::string> & args, std::istream & in, bool dump);
/* bin: print the binary file as values (cmds: ADDR:FORMAT[:COUNT], ADDRh:FORMAT[:COUNT]);
   no cmds: the commands are read from the input until "end" */
bool bin(const std::string & file, const std::vector<std::string> & cmds, std::istream & in, bool print_address);
/* csv: each line of the input is comma separated values; print them as hex in the format */
void csv(const std::vector<std::string> & args, std::istream & in);
/* hex2bin: write the hex data of the input to the file */
bool hex2bin(const std::string & file, std::istream & in);
}

#endif /* EMBKIT_BIN2FORMAT_HPP_ */
