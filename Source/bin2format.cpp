/**
 * embkit
 *
 * @file    bin2format.cpp
 * @brief   bin2format of MyUtilities as ekit sub commands: conv, bin, csv, hex2bin
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * The converter is BinaryConverter of MyUtilities/bin2format.cpp (Revision 0.08.05) with the
 * classes of MyUtilities/CppUtilities.hpp. Those classes have the same names as the classes of
 * embkit.hpp (BinaryControl, CppRegexp), so they are put in the namespace mu here.
 * Changes: no boost (the CSV line is split here), a '\r' at the end of a line is removed,
 * and an error is reported to the caller instead of printed.
 */

/* the headers that CppUtilities.hpp includes: included here first, outside of the namespace */
#include <iostream>
#include <fstream>
#include <sstream>
#include <memory>
#include <list>
#include <vector>
#include <map>
#include <string>
#include <algorithm>
#include <regex>
#include <thread>
#include <mutex>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>

namespace mu
{
#include "CppUtilities.hpp"
}

#include "bin2format.hpp"

namespace
{
using mu::BinaryControl;
using mu::ClsValue;
using mu::CppRegexp;

/* a line of the input without the '\r' of CR LF */
bool get_line(std::istream & in, std::string & str)
{
    if(!std::getline(in, str)) { return false; }
    if(!str.empty() && ('\r' == str.back())) { str.pop_back(); }
    return true;
}

/* CSV fields like boost::escaped_list_separator<char>: ',' separates, '"' quotes, '\' escapes */
std::list<std::string> split_csv(const std::string & str)
{
    std::list<std::string> list;
    if(str.empty()) { return list; }        /* no field, as boost */
    std::string field;
    bool quote = false;
    for(size_t idx = 0; idx < str.size(); idx ++)
    {
        char ch = str[idx];
        if(('\\' == ch) && (idx + 1 < str.size()))
        {
            char next = str[++ idx];
            field += ('n' == next ? '\n' : next);
        }
        else if('"' == ch) { quote = !quote; }
        else if((',' == ch) && !quote) { list.push_back(field); field.clear(); }
        else { field += ch; }
    }
    list.push_back(field);
    return list;
}

class BinaryConverter
{
    class ArgItem
    {
    public:
        size_t          cmd;
        std::regex      reg;
        std::string     str;
        ArgItem(void)                                                   : cmd(-1), reg(""), str("") { }
        ArgItem(size_t c, const std::string & r, const std::string & s) : cmd(c),  reg(r),  str(s)  { }
    };
private:
    bool f_dump    = false;
    bool f_addr    = false;
    std::list<ArgItem> args;
    BinaryControl   bin;
public:
    BinaryConverter(void) {}
    virtual ~BinaryConverter(void) {}
    void set_dump(bool flag)          { f_dump  = flag; }
    void set_print_address(bool flag) { f_addr  = flag; }
    void set_arg(const std::string & str)
    {
        CppRegexp reg_arg({ "^/(.*)/$", "^s/(.*)/([^/]*)/$", "^p/(.*)/([^/]*)/$", "^/(.*)/:([0-9cbswidjqfvSWIDJQFVaAhH ]+)$", "^[0-9cbswidjqfvSWIDJQFVaAhH ]+$" });
        size_t cmd = reg_arg.select(str);
        std::vector<std::function<void()>> act =
        {
            /* 0: grep      */ [&]() { std::string reg = reg_arg.replace(cmd, str, "$1");                                                    ArgItem arg(cmd, reg, str); args.push_back(arg); },
            /* 1: reprace   */ [&]() { std::string reg = reg_arg.replace(cmd, str, "$1"); std::string rep = reg_arg.replace(cmd, str, "$2"); ArgItem arg(cmd, reg, rep); args.push_back(arg); },
            /* 2: print     */ [&]() { std::string reg = reg_arg.replace(cmd, str, "$1"); std::string rep = reg_arg.replace(cmd, str, "$2"); ArgItem arg(cmd, reg, rep); args.push_back(arg); },
            /* 3: pattern   */ [&]() { std::string reg = reg_arg.replace(cmd, str, "$1"); std::string fmt = reg_arg.replace(cmd, str, "$2"); ArgItem arg(cmd, reg, fmt); args.push_back(arg); },
            /* 4: default   */ [&]() { std::string reg(".");                                                                                 ArgItem arg(cmd, reg, str); args.push_back(arg); }
        };
        if(cmd < act.size()) { (act[cmd])(); }
        else                 { throw std::runtime_error("not a format, /REGEX/, s/REGEX/TEXT/, p/REGEX/TEXT/ or /REGEX/:FORMAT: " + str); }
    }
    size_t arg_size(void) const { return args.size(); }
    void print(std::vector<ClsValue> list)
    {
        if(0 < list.size())
        {
            size_t idx = 0, tail = list.size() - 1;
            for(auto & v : list)
            {
                std::cout << v.str();
                if(idx != tail) { std::cout << ", "; }
                idx ++;
            }
        }
    }

    //---------------------------------------------------------------------------------------------------------------------
    void convert(const std::string & org)
    {
        std::string str(org);
        BinaryControl bin;
        bool f_print = true;
        bool f_loop  = true;
        bool f_print_csv = false;
        std::vector<std::function<void(ArgItem &)>> act =
        {
            /* 0: grep      */ [&](ArgItem & cmd) { if(std::regex_search(str, cmd.reg)) { f_print = true; } else { f_print = false; f_loop = false; } },
            /* 1: reprace   */ [&](ArgItem & cmd) { f_print = true; str = std::regex_replace(str, cmd.reg, cmd.str); },
            /* 2: print     */ [&](ArgItem & cmd)
            {
                f_print = true;
                if(std::regex_search(str, cmd.reg)) { std::cout << std::regex_replace(str, cmd.reg, cmd.str); }
                else                                { std::cout << str; }
            },
            /* 3: pattern   */ [&](ArgItem & cmd) { },
            /* 4: default   */ [&](ArgItem & cmd) {}
        };
        std::vector<std::function<void(ArgItem &)>> act2 =
        {
            /* 0: grep      */ [&](ArgItem & cmd) { },
            /* 1: reprace   */ [&](ArgItem & cmd) { },
            /* 2: print     */ [&](ArgItem & cmd) { },
            /* 3: pattern   */ [&](ArgItem & cmd)
            {
                    std::string hex = bin.dump();
                    if(std::regex_search(hex, cmd.reg))
                    {
                        f_print = false;
                        if(f_dump) { std::cout << ", "; }
                        if(f_print_csv) { std::cout << ", "; }
                        print(bin.get(cmd.str));
                        f_print_csv = true;
                    }
            },
            /* 4: default   */ [&](ArgItem & cmd)
            {
                    f_print = false;
                    if(f_dump) { std::cout << ", "; }
                    if(f_print_csv) { std::cout << ", "; }
                    print(bin.get(cmd.str));
                    f_print_csv = true;
            }
        };
        for(auto & cmd : args)
        {
            if(!f_loop) break;
            if(cmd.cmd < act.size()) { (act[cmd.cmd])(cmd); }
        }
        if(f_print)
        {
            { BinaryControl temp(str); bin.swap(temp); }
            if(f_dump) { std::cout << bin.dump(); f_print = false; }
            for(auto & cmd : args)
            {
                bin.set_pos(0);
                if(cmd.cmd < act2.size()) { (act2[cmd.cmd])(cmd); }
            }
            if(f_print) { std::cout << str; }
            std::cout << std::endl;
        }
    }
    //---------------------------------------------------------------------------------------------------------------------
    void loadBinary(const std::string & fname)
    {
        BinaryControl temp(fname, 1);
        bin.swap(temp);
    }
    void print_bin(const std::string & str)
    {
        CppRegexp reg_cmd({
                "^([0-9]+):([^:]+)$",
                "^([0-9]+):([^:]+):([0-9]+)$",

                "^([0-9a-fA-F \\[\\]\\-\\.\\{\\}]+)h:([^:]+)$",
                "^([0-9a-fA-F \\[\\]\\-\\.\\{\\}]+)h:([^:]+):([0-9]+)$",

                "^/([0-9a-fA-F \\[\\]\\-\\.\\{\\}]+)/:([^:]+)$",
                "^([0-9]+):/([0-9a-fA-F \\[\\]\\-\\.\\{\\}]+)/:([^:]+)$",
                "^([0-9a-fA-F \\[\\]\\-\\.\\{\\}]+)h:/([0-9a-fA-F \\[\\]\\-\\.\\{\\}]+)/:([^:]+)$" });
        auto idx = reg_cmd.select(str);
        std::list<size_t> list_addr;
        size_t count = 1;
        std::string addr;
        std::string fmt("");
        std::string find("");
        std::vector<std::function<void()>> act =
        {
            /* 0: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr.push_back(stoi(addr));     fmt  = reg_cmd.replace(idx, str, "$2"); },
            /* 1: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr.push_back(stoi(addr));     fmt  = reg_cmd.replace(idx, str, "$2"); auto n(reg_cmd.replace(idx, str, "$3")); count = stoi(n); },

            /* 2: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr = bin.toAddressList(addr); fmt  = reg_cmd.replace(idx, str, "$2"); },
            /* 3: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr = bin.toAddressList(addr); fmt  = reg_cmd.replace(idx, str, "$2"); auto n(reg_cmd.replace(idx, str, "$3")); count = stoi(n); },

            /* 4: */ [&]() { list_addr.push_back(0);                                                      find = reg_cmd.replace(idx, str, "$1"); fmt = reg_cmd.replace(idx, str, "$2"); },
            /* 5: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr.push_back(stoi(addr));     find = reg_cmd.replace(idx, str, "$2"); fmt = reg_cmd.replace(idx, str, "$3"); },
            /* 6: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr = bin.toAddressList(addr); find = reg_cmd.replace(idx, str, "$2"); fmt = reg_cmd.replace(idx, str, "$3"); }
        };
        if(idx < act.size())
        {
            (act[idx])();
            if(idx < 4)
            {
                for(auto & addr : list_addr)
                {
                    bin.set_pos(addr);
                    for(size_t cnt=0; cnt < count; cnt++)
                    {
                        if(f_addr) { std::printf("%08lX: ", static_cast<unsigned long>(bin.get_pos())); }
                        print(bin.get(fmt));
                        std::cout << std::endl;
                    }
                }
                return;
            } else { }
        }
    }
    //---------------------------------------------------------------------------------------------------------------------
    void print_csv(std::string & org)
    {
        std::string str(org);
        bool f_print = true;
        bool f_loop  = true;
        BinaryControl bin;
        std::vector<std::function<void(ArgItem &)>> act =
        {
            /* 0: grep      */ [&](ArgItem & cmd) { if(std::regex_search(str, cmd.reg)) { f_print = true; } else { f_print = false; f_loop = false; }        },
            /* 1: reprace   */ [&](ArgItem & cmd) { if(std::regex_search(str, cmd.reg)) { f_print = true; str = std::regex_replace(str, cmd.reg, cmd.str); } },
            /* 2: print     */ [&](ArgItem & cmd) { },
            /* 3: pattern   */ [&](ArgItem & cmd) { },
            /* 4: default   */ [&](ArgItem & cmd)
            {
                f_print = false;
                f_loop  = false;
                bin.set(split_csv(str), cmd.str);
                std::cout << bin.dump();
            }
        };
        for(auto & cmd : args) { if(!f_loop) break; if(cmd.cmd < 3) { (act[cmd.cmd])(cmd); } }
        if(f_print)
        {
            for(auto & cmd : args)
            {
                if(!f_loop) break;
                if(cmd.cmd == 4) { (act[cmd.cmd])(cmd); break; }
            }
            if(f_print) { std::cout << str; }
            std::cout << std::endl;
        }
    }

    //---------------------------------------------------------------------------------------------------------------------
    void in(std::string & str)
    {
        BinaryControl temp(str);
        bin += temp;
    }
    bool output(const std::string & fname)
    {
        std::ofstream ofs(fname, std::ios::binary);
        if(!ofs) { return false; }
        ofs.write(reinterpret_cast<const char *>(bin.data()), bin.size());
        return true;
    }
};

} /* namespace */

namespace b2f
{
void conv(const std::vector<std::string> & args, std::istream & in, bool dump)
{
    BinaryConverter bin;
    bin.set_dump(dump);
    for(auto & arg : args) { bin.set_arg(arg); }
    std::string str;
    while(get_line(in, str)) { bin.convert(str); }
}

bool bin(const std::string & file, const std::vector<std::string> & cmds, std::istream & in, bool print_address)
{
    if(!std::filesystem::exists(file)) { return false; }
    BinaryConverter bin;
    bin.set_print_address(print_address);
    bin.loadBinary(file);
    for(auto & cmd : cmds) { bin.print_bin(cmd); }
    if(cmds.empty())
    {
        std::string str;
        while(get_line(in, str))
        {
            if(str == "end") { break; }
            bin.print_bin(str);
        }
    }
    return true;
}

void csv(const std::vector<std::string> & args, std::istream & in)
{
    BinaryConverter bin;
    for(auto & arg : args) { bin.set_arg(arg); }
    std::string str;
    while(get_line(in, str)) { bin.print_csv(str); }
}

bool hex2bin(const std::string & file, std::istream & in)
{
    BinaryConverter bin;
    std::string str;
    while(get_line(in, str)) { bin.in(str); }
    return bin.output(file);
}
}
