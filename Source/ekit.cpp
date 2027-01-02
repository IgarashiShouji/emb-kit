/**
 * embkit (smon)
 *
 * @file    ekit.cpp
 * @brief   ekit command: sub commands
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 *   ekit SUBCOMMAND [options] [arguments]       (a link named ek works the same)
 *
 * conv, bin, csv and hex2bin are bin2format of MyUtilities (bin2format.cpp).
 * mon, send, edit and run use the application (the built-in mruby scripts and the mruby
 * classes) with the same option names as the smon command line (smon_options()).
 * gitdiff is gitdiff.cpp (with linux-git.cpp or mingw-git.cpp).
 * ports, crc, qr, pack, test, version and help are done here.
 */

#include "embkit.hpp"
#include "ComList.hpp"
#include "PipeList.hpp"
#include "bin2format.hpp"
#include "device.hpp"
#include "gitdiff.hpp"
#include "pack.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>

/* the self test in the binary (help.s): test/run.rb, test/t_*.rb, test/data/* (Makefile) */
extern "C"
{
extern const char    test_comp[];
extern unsigned int  test_comp_size;
extern const char    license_comp[];       /* LICENSE, THIRD-PARTY-NOTICES.txt */
extern unsigned int  license_comp_size;
extern const char    scripts_comp[];       /* scripts/*.rb: xymodem.rb, ... */
extern unsigned int  scripts_comp_size;
}

namespace
{

struct SubCommand
{
    const char * name;
    const char * alias;
    const char * args;      /* usage after "ekit name" */
    const char * summary;
    int (*run)(const std::string & cmd, const SubCommand & sub, int argc, char * argv[]);
};

std::string usage(const std::string & cmd, const SubCommand & sub)
{
    return cmd + " " + sub.name + " " + sub.args;
}

/* the sub command's own options: parse argv[2..], print the usage for -h */
bool parse_options(CmdOptions & opts, const std::string & cmd, const SubCommand & sub, int argc, char * argv[], bool stop_at_arg = false)
{
    opts.add("help,h", CmdOptions::NoArg, "help");
    opts.parse(argc, argv, 2, stop_at_arg);
    if(opts.count("help"))
    {
        std::cout << sub.summary << std::endl << std::endl;
        std::cout << "usage: " << usage(cmd, sub) << std::endl << std::endl;
        std::cout << opts << std::endl;
        return false;
    }
    return true;
}

int usage_error(const std::string & cmd, const SubCommand & sub, const std::string & msg)
{
    std::cerr << msg << std::endl;
    std::cerr << "usage: " << usage(cmd, sub) << std::endl;
    return 1;
}

/* timer options of the serial port sub commands */
void add_timer_options(CmdOptions & opts)
{
    opts.add("gap,g",  CmdOptions::String, "gap time out [ms] (default   30; 0.1 ms steps, e.g. 1.2)")
        .add("timer,t", CmdOptions::String, "time out 1 [ms]  (default  300)")
        .add("timer2",  CmdOptions::String, "time out 2 [ms]  (default  500)")
        .add("timer3",  CmdOptions::String, "time out 3 [ms]  (default 1000)");
}

void copy_timer_options(const CmdOptions & from, CmdOptions & to)
{
    for(auto name : { "gap", "timer", "timer2", "timer3" })
    {
        if(from.count(name)) { to.set(name, from[name].as<std::string>()); }
    }
}

/* ---------------------------------------------------------------- mon */
int sub_mon(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    add_timer_options(opts);
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(opts.positional().empty()) { return usage_error(cmd, sub, "no serial port"); }
    CmdOptions app = smon_options(cmd);
    copy_timer_options(opts, app);
    for(auto & port : opts.positional()) { app.push_arg(port); }
    return run_application(argv[0], app);
}

/* ---------------------------------------------------------------- send */
int sub_send(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    add_timer_options(opts);
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(opts.positional().empty()) { return usage_error(cmd, sub, "no serial port"); }
    CmdOptions app = smon_options(cmd);
    copy_timer_options(opts, app);
    app.set("oneline");
    for(auto & arg : opts.positional()) { app.push_arg(arg); }
    return run_application(argv[0], app);
}

/* ---------------------------------------------------------------- edit */
int sub_edit(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(!opts.positional().empty()) { return usage_error(cmd, sub, "no argument is used"); }
    CmdOptions app = smon_options(cmd);
    app.set("bin-edit");
    return run_application(argv[0], app);
}

/* ---------------------------------------------------------------- run */
int sub_run(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    add_timer_options(opts);
    opts.add("key,k", CmdOptions::String, "the password of an encrypted PACK.lz4 (else EKIT_PACK_KEY, else asked)");
    if(!parse_options(opts, cmd, sub, argc, argv, true)) { return 0; }
    auto & pos = opts.positional();
    if(pos.empty()) { return usage_error(cmd, sub, "no script"); }
    if(opts.count("key")) { pack::set_key(gitdiff::arg_to_utf8(opts["key"].as<std::string>())); }
    CmdOptions app = smon_options(cmd);
    copy_timer_options(opts, app);
    app.set("mruby-script", pos[0]);
    for(size_t idx = 1; idx < pos.size(); idx ++) { app.push_arg(pos[idx]); }
    return run_application(argv[0], app);
}

/* ---------------------------------------------------------------- ports */
int sub_ports(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("pipe,p", CmdOptions::NoArg, "named pipes instead of serial ports");
    opts.add("all,a",  CmdOptions::NoArg, "serial ports, I2C buses and SPI devices (Linux)");
    opts.add("i2c",    CmdOptions::NoArg, "I2C buses (Linux; with --spi: both)");
    opts.add("spi",    CmdOptions::NoArg, "SPI devices (Linux; with --i2c: both)");
    opts.add("open-list", CmdOptions::NoArg, "* in front of a port in use (Linux: with the processes; Windows: the port is opened for a moment)");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    std::list<std::string> list;
    if(opts.count("pipe")) { PipeList pipes; list = pipes.ref(); }
    else
    {
        bool all = opts.count("all") > 0;
        bool i2c = all || opts.count("i2c"), spi = all || opts.count("spi");
        if(all || (!i2c && !spi)) { ComList ports; list = ports.ref(); }
        if(i2c) { list.splice(list.end(), i2c_port_list()); }
        if(spi) { list.splice(list.end(), spi_port_list()); }
    }
    std::vector<std::regex> regs;
    for(auto & arg : opts.positional()) { regs.push_back(std::regex(arg)); }
    std::list<std::string> matched;
    for(auto & name : list)
    {
        bool match = true;
        for(auto & reg : regs)
        {
            if(!std::regex_search(name, reg)) { match = false; break; }
        }
        if(match) { matched.push_back(name); }
    }
    if(opts.count("open-list") && !opts.count("pipe")) { matched = mark_open_ports(matched); }
    for(auto & name : matched) { std::cout << name << std::endl; }
    return 0;
}

/* ---------------------------------------------------------------- crc */
int sub_crc(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("type,t", CmdOptions::String, "crc16 (MODBUS, default), crc8, crc32, sum, xsum");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(opts.positional().empty()) { return usage_error(cmd, sub, "no data"); }
    std::string type = opts.count("type") ? opts["type"].as<std::string>() : "crc16";
    if((type != "crc16") && (type != "crc8") && (type != "crc32") && (type != "sum") && (type != "xsum"))
    {
        return usage_error(cmd, sub, "unknown type: " + type);
    }
    for(auto arg : opts.positional())
    {
        BinaryControl bin(arg);
        char text[16] = { 0 };
        if(type == "crc16")      { std::snprintf(text, sizeof(text), "%04X", bin.modbus_crc16()); }
        else if(type == "crc8")  { std::snprintf(text, sizeof(text), "%02X", bin.crc8());         }
        else if(type == "crc32") { std::snprintf(text, sizeof(text), "%08X", bin.crc32());        }
        else if(type == "sum")   { std::snprintf(text, sizeof(text), "%02X", bin.sum());          }
        else                     { std::snprintf(text, sizeof(text), "%02X", bin.xsum());         }
        std::cout << text << ": " << arg << std::endl;
    }
    return 0;
}

/* ---------------------------------------------------------------- qr */
int sub_qr(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(1 != opts.positional().size()) { return usage_error(cmd, sub, "give one text (quote it if it has spaces)"); }
    std::cout << makeQRsvg(opts.positional()[0]);
    return 0;
}

/* ---------------------------------------------------------------- conv, bin, csv, hex2bin (bin2format) */
/* the input lines: the file of -f, or the standard input */
std::istream & input_of(const CmdOptions & opts, std::ifstream & file)
{
    if(!opts.count("file")) { return std::cin; }
    auto name = opts["file"].as<std::string>();
    file.open(name);
    if(!file.is_open()) { throw std::runtime_error("file not found: " + name); }
    return file;
}

int sub_conv(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("file,f", CmdOptions::String, "input file (default: standard input)")
        .add("hex,x",  CmdOptions::String, "convert this hex data instead of the input")
        .add("dump,d", CmdOptions::NoArg,  "print the hex data before the values");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(opts.positional().empty()) { return usage_error(cmd, sub, "no format"); }
    std::ifstream file;
    std::istringstream hex(opts.count("hex") ? opts["hex"].as<std::string>() : "");
    std::istream & in = (opts.count("hex") ? hex : input_of(opts, file));
    b2f::conv(opts.positional(), in, (0 < opts.count("dump")));
    return 0;
}

int sub_bin(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("address,a", CmdOptions::NoArg, "print the address of each line");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    auto & pos = opts.positional();
    if(pos.empty()) { return usage_error(cmd, sub, "no file"); }
    std::vector<std::string> cmds(pos.begin() + 1, pos.end());
    if(!b2f::bin(pos[0], cmds, std::cin, (0 < opts.count("address"))))
    {
        std::cerr << "file not found: " << pos[0] << std::endl;
        return 1;
    }
    return 0;
}

int sub_csv(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("file,f", CmdOptions::String, "input file (default: standard input)");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(opts.positional().empty()) { return usage_error(cmd, sub, "no format"); }
    std::ifstream file;
    b2f::csv(opts.positional(), input_of(opts, file));
    return 0;
}

int sub_hex2bin(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("file,f", CmdOptions::String, "input file (default: standard input)");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    if(1 != opts.positional().size()) { return usage_error(cmd, sub, "give one output file"); }
    std::ifstream file;
    if(!b2f::hex2bin(opts.positional()[0], input_of(opts, file)))
    {
        std::cerr << "file open error: " << opts.positional()[0] << std::endl;
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- gpio, i2c, spi (device.hpp) */
int device_error(const std::exception & exp)
{
    std::cerr << exp.what() << std::endl;
    return 1;
}

std::string time_text(uint64_t ns)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%llu.%09llu", static_cast<unsigned long long>(ns / 1000000000ULL), static_cast<unsigned long long>(ns % 1000000000ULL));
    return text;
}

int sub_gpio(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("chip,c",    CmdOptions::String, "GPIO chip: N, gpiochipN or /dev/gpiochipN (default: the chip of the 40 pin header)")
        .add("bias,b",    CmdOptions::String, "get, wait: bias of the input: up, down or off")
        .add("timeout,t", CmdOptions::UInt,   "wait: time out [ms] (default: no time out)")
        .add("count,n",   CmdOptions::UInt,   "wait: number of edges (default 1)")
        .add("hold",      CmdOptions::UInt,   "set: keep the pins for this time [ms] before the end");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    auto & pos = opts.positional();
    if(pos.empty()) { return usage_error(cmd, sub, "no action (chips, get, set or wait)"); }
    std::string chip = (opts.count("chip") ? opts["chip"].as<std::string>() : "");
    std::string bias = (opts.count("bias") ? opts["bias"].as<std::string>() : "");
    std::vector<std::string> args(pos.begin() + 1, pos.end());
    try
    {
        if("chips" == pos[0])
        {
            auto header = device::GpioChip::header_chip();
            for(auto & info : device::GpioChip::chips())
            {
                std::cout << info.path << " [" << info.label << "] " << info.lines << " lines"
                          << ((info.path == header) ? " (header)" : "") << std::endl;
            }
            return 0;
        }
        if("get" == pos[0])
        {
            if(args.empty()) { return usage_error(cmd, sub, "get: no pin"); }
            device::GpioChip gpio(chip);
            for(auto & arg : args)
            {
                auto pin = static_cast<unsigned>(device::to_number(arg));
                if(!bias.empty()) { gpio.input(pin, bias); }
                std::cout << pin << ": " << gpio.get(pin) << std::endl;
            }
            return 0;
        }
        if("set" == pos[0])
        {
            if(args.empty()) { return usage_error(cmd, sub, "set: no PIN=VALUE"); }
            device::GpioChip gpio(chip);
            for(auto & arg : args)
            {
                auto eq = arg.find('=');
                if(std::string::npos == eq) { return usage_error(cmd, sub, "set: PIN=VALUE: " + arg); }
                gpio.set(static_cast<unsigned>(device::to_number(arg.substr(0, eq))), (0 != device::to_number(arg.substr(eq + 1))));
            }
            if(opts.count("hold")) { std::this_thread::sleep_for(std::chrono::milliseconds(opts["hold"].as<unsigned int>())); }
            return 0;
        }
        if("wait" == pos[0])
        {
            if((args.size() < 1) || (2 < args.size())) { return usage_error(cmd, sub, "wait: PIN [rising|falling|both]"); }
            auto pin    = static_cast<unsigned>(device::to_number(args[0]));
            auto edge   = ((2 == args.size()) ? args[1] : std::string("both"));
            int timeout = (opts.count("timeout") ? static_cast<int>(opts["timeout"].as<unsigned int>()) : -1);
            unsigned count = (opts.count("count") ? opts["count"].as<unsigned int>() : 1);
            device::GpioChip gpio(chip);
            uint64_t last = 0;
            for(unsigned idx = 0; idx < count; idx ++)
            {
                device::GpioEvent ev;
                if(!gpio.wait(pin, edge, timeout, ev, bias))
                {
                    std::cout << pin << ": time out" << std::endl;
                    return 1;
                }
                std::cout << pin << ": " << (ev.rising ? "rising " : "falling") << " " << time_text(ev.time_ns);
                if(0 < idx) { std::cout << " (+" << time_text(ev.time_ns - last) << ")"; }
                std::cout << std::endl;
                last = ev.time_ns;
            }
            return 0;
        }
    }
    catch(const std::exception & exp) { return device_error(exp); }
    return usage_error(cmd, sub, "unknown action: " + pos[0]);
}

int sub_i2c(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    auto & pos = opts.positional();
    if(pos.size() < 2) { return usage_error(cmd, sub, "give BUS scan, or BUS,ADDRESS and the data"); }
    try
    {
        std::string path; int address;
        device::I2cBus::parse(pos[0], path, address);
        bool scan = ((2 == pos.size()) && ("scan" == pos[1]));
        if(!scan && (address < 0)) { return usage_error(cmd, sub, "no address: BUS,ADDRESS"); }
        device::I2cBus bus(path);
        if(scan)
        {
            for(auto addr : bus.scan())
            {
                char text[8];
                std::snprintf(text, sizeof(text), "0x%02X", addr);
                std::cout << text << std::endl;
            }
            return 0;
        }
        std::vector<device::I2cMessage> msgs;
        for(size_t idx = 1; idx < pos.size(); idx ++)
        {
            auto & arg = pos[idx];
            if(0 == arg.rfind("r:", 0))      { msgs.push_back({ true,  {}, static_cast<size_t>(device::to_number(arg.substr(2))) }); }
            else if(0 == arg.rfind("w:", 0)) { msgs.push_back({ false, device::from_hex(arg.substr(2)), 0 }); }
            else                             { msgs.push_back({ false, device::from_hex(arg), 0 }); }
        }
        bus.transfer(address, msgs);
        for(auto & msg : msgs)
        {
            if(msg.read) { std::cout << device::to_hex(msg.data) << std::endl; }
        }
    }
    catch(const std::exception & exp) { return device_error(exp); }
    return 0;
}

int sub_spi(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("speed,s", CmdOptions::String, "clock [Hz]: 1000000, 500k, 10M (default 1M)")
        .add("mode,m",  CmdOptions::UInt, "SPI mode 0 to 3 (default 0)");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    auto & pos = opts.positional();
    if(pos.size() < 2) { return usage_error(cmd, sub, "give DEVICE and the data"); }
    try
    {
        std::string path; uint32_t speed = 1000000; int mode = 0;
        device::SpiDev::parse(pos[0], path, speed, mode);
        if(opts.count("speed") && !device::SpiDev::parse_speed(opts["speed"].as<std::string>(), speed))
        {
            return usage_error(cmd, sub, "speed is like 1000000, 500k or 10M: " + opts["speed"].as<std::string>());
        }
        if(opts.count("mode"))  { mode  = static_cast<int>(opts["mode"].as<unsigned int>()); }
        device::SpiDev spi(path, speed, mode);
        for(size_t idx = 1; idx < pos.size(); idx ++)
        {
            auto & arg = pos[idx];
            if(0 == arg.rfind("r:", 0))
            {
                std::cout << device::to_hex(spi.write_read({}, static_cast<size_t>(device::to_number(arg.substr(2))))) << std::endl;
            }
            else if((idx + 1 < pos.size()) && (0 == pos[idx + 1].rfind("r:", 0)))
            {
                /* HEX r:N: send HEX, then read N bytes in the same chip select */
                auto size = static_cast<size_t>(device::to_number(pos[idx + 1].substr(2)));
                std::cout << device::to_hex(spi.write_read(device::from_hex(arg), size)) << std::endl;
                idx ++;
            }
            else
            {
                std::cout << device::to_hex(spi.transfer(device::from_hex(arg))) << std::endl;
            }
        }
    }
    catch(const std::exception & exp) { return device_error(exp); }
    return 0;
}

/* ---------------------------------------------------------------- pack, test */
const char * pack_help =
    "A pack is one file with scripts (and other files) compressed by LZ4.\n"
    "\n"
    "  ekit pack app.lz4 app/            every file under app/ (names relative to app/)\n"
    "  ekit pack app.lz4 a.rb lib/b.rb   the files, with the names as given\n"
    "  ekit run app.lz4 [ARGS...]        run the .rb files of the pack in the order of the names\n"
    "  ekit run lib.rb,app.lz4           a pack can be one of several scripts\n"
    "  smon -m app.lz4                   the same with the smon command line\n"
    "  ekit pack -l app.lz4              list the files (\"not run\": not a .rb file)\n"
    "  ekit pack -x DIR app.lz4          write the files to DIR\n"
    "\n"
    "Encrypted pack (the sources cannot be read without the password; without -k / -e a pack is\n"
    "not encrypted, as before, and EKIT_PACK_KEY does not change that):\n"
    "  ekit pack -k PASSWORD app.lz4 app/  encrypt with the password\n"
    "  ekit pack -e app.lz4 app/           encrypt; the password from EKIT_PACK_KEY, else asked twice\n"
    "  ekit run [-k PASSWORD] app.lz4      run, pack -l and pack -x need the password: -k, else\n"
    "                                      EKIT_PACK_KEY, else it is asked on the terminal\n"
    "The scripts are decrypted in memory only. It keeps the sources from being read in the file;\n"
    "it does not keep them from a debugger on the running ekit.\n"
    "\n"
    "Name the files for the order, e.g. 00_lib.rb, 10_main.rb (lib/x.rb comes before main.rb).\n"
    "Only the .rb files run; other files are kept in the pack (pack -x writes them).\n"
    "An error shows the script as app.lz4:main.rb:LINE.\n";

int sub_pack(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("list,l",    CmdOptions::NoArg,  "list the files of PACK")
        .add("extract,x", CmdOptions::String, "write the files of PACK to DIR")
        .add("encrypt,e", CmdOptions::NoArg,  "encrypt PACK (the password: EKIT_PACK_KEY, else asked twice)")
        .add("key,k",     CmdOptions::String, "the password: encrypt PACK with it, or for -l / -x of an encrypted PACK");
    if(!parse_options(opts, cmd, sub, argc, argv))
    {
        std::cout << pack_help << std::endl;
        return 0;
    }
    auto & pos = opts.positional();
    try
    {
        if(opts.count("key")) { pack::set_key(gitdiff::arg_to_utf8(opts["key"].as<std::string>())); }
        if(opts.count("list") || opts.count("extract"))
        {
            if(1 != pos.size()) { return usage_error(cmd, sub, "give one PACK"); }
            auto files = pack::load(pos[0]);
            if(opts.count("extract")) { pack::extract(opts["extract"].as<std::string>(), files, true); }
            else
            {
                for(auto & file : files)
                {
                    std::cout << file.first << "  " << file.second.size() << (pack::is_script(file.first) ? "" : "  (not run)") << std::endl;
                }
            }
            return 0;
        }
        if(pos.size() < 2) { return usage_error(cmd, sub, "give PACK.lz4 and the files (or directories)"); }
        if(!pack::has_pack_ext(pos[0])) { return usage_error(cmd, sub, "the name of PACK ends with .lz4: " + pos[0]); }
        auto files = pack::collect(std::vector<std::string>(pos.begin() + 1, pos.end()));
        auto data  = pack::encode(files);
        bool encrypted = opts.count("encrypt") || opts.count("key");
        if(encrypted) { data = pack::encrypt(data, pack::key(pos[0], true)); }
        std::ofstream fout(pos[0], std::ios::binary | std::ios::trunc);
        if(!fout.is_open()) { throw std::runtime_error("pack: write error: " + pos[0]); }
        fout.write(data.data(), static_cast<std::streamsize>(data.size()));
        if(!fout) { throw std::runtime_error("pack: write error: " + pos[0]); }
        size_t scripts = 0;
        for(auto & file : files) { if(pack::is_script(file.first)) { scripts ++; } }
        std::cout << pos[0] << ": " << files.size() << " files (" << scripts << " scripts), " << data.size() << " bytes" << (encrypted ? ", encrypted" : "") << std::endl;
        return 0;
    }
    catch(const std::exception & exp)
    {
        std::cerr << exp.what() << std::endl;
        return 1;
    }
}

int sub_test(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("list,l",    CmdOptions::NoArg,  "list the files of the self test")
        .add("extract,x", CmdOptions::String, "write the files of the self test to DIR (no run), e.g. to write a script")
        .add("dir,d",     CmdOptions::String, "run in DIR and keep the files, work/ and result.txt there (default: a temporary directory, removed at the end)");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    try
    {
        auto files = pack::decode(test_comp, test_comp_size, "self test");
        if(opts.count("list"))
        {
            for(auto & file : files) { std::cout << file.first << "  " << file.second.size() << std::endl; }
            return 0;
        }
        if(opts.count("extract"))
        {
            pack::extract(opts["extract"].as<std::string>(), files, true);
            return 0;
        }
        bool keep = (0 != opts.count("dir"));
        std::filesystem::path dir;
        if(keep) { dir = opts["dir"].as<std::string>(); }
        else
        {
            auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
            dir = std::filesystem::temp_directory_path() / ("ekit-test-" + std::to_string(tick));
            if(std::filesystem::exists(dir)) { throw std::runtime_error("test: already exists: " + dir.string()); }
        }
        dir = std::filesystem::absolute(dir);
        pack::extract(dir.string(), files, false);
        CmdOptions app = smon_options(cmd);
        app.set("mruby-script", (dir / "run.rb").string());
        for(auto & arg : opts.positional()) { app.push_arg(arg); }
        auto cwd = std::filesystem::current_path();
        int status = run_application(argv[0], app);
        std::filesystem::current_path(cwd);     /* run.rb moves to its directory */
        if(keep) { std::cout << "result: " << (dir / "result.txt").string() << std::endl; }
        else
        {
            std::error_code err;
            std::filesystem::remove_all(dir, err);  /* the temporary directory made above */
        }
        return status;
    }
    catch(const std::exception & exp)
    {
        std::cerr << exp.what() << std::endl;
        return 1;
    }
}

/* ---------------------------------------------------------------- xmodem / ymodem (#9) */
/* the script in the binary (scripts/xymodem.rb) does the work; -x DIR writes it to change it for a
   device (then: ekit run xymodem.rb xmodem|ymodem ...) */
int sub_script(const std::string & script, const char * proto, const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    std::vector<std::string> args(argv + 2, argv + argc);
    try
    {
        if(!args.empty() && (("-x" == args[0]) || ("--extract" == args[0])))
        {
            if(args.size() != 2) { return usage_error(cmd, sub, "give the directory: -x DIR"); }
            pack::Files files;
            for(auto & file : pack::decode(scripts_comp, scripts_comp_size, "scripts"))
            {
                if(script == file.first) { files.push_back(file); }
            }
            pack::extract(args[1], files, true);
            return 0;
        }
        CmdOptions app = smon_options(cmd);
        app.set("mruby-script", "ekit:" + script);
        if(nullptr != proto) { app.push_arg(proto); }
        for(auto & arg : args) { app.push_arg(arg); }
        return run_application(argv[0], app);
    }
    catch(const std::exception & exp)
    {
        std::cerr << exp.what() << std::endl;
        return 1;
    }
}
int sub_xmodem(const std::string & cmd, const SubCommand & sub, int argc, char * argv[]) { return sub_script("xymodem.rb", "xmodem", cmd, sub, argc, argv); }
int sub_ymodem(const std::string & cmd, const SubCommand & sub, int argc, char * argv[]) { return sub_script("xymodem.rb", "ymodem", cmd, sub, argc, argv); }
/* HART (#29): scripts/hart.rb */
int sub_hart(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])   { return sub_script("hart.rb", nullptr, cmd, sub, argc, argv); }

/* ---------------------------------------------------------------- gitdiff */
int sub_gitdiff(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("repo,r",         CmdOptions::String, "repository (default: the current directory)")
        .add("encoding,e",     CmdOptions::String, "encodings of the files, tried in this order (default: UTF-8,CP932), e.g. GB18030,UTF-8")
        .add("title,t",        CmdOptions::String, "title: TITLE PATH: A(ENC),B(ENC) at the top")
        .add("output,o",       CmdOptions::String, "output directory (default: the current directory)")
        .add("width-size,w",   CmdOptions::String, "width of the text: 0 (auto, default), WIDTH or WIDTH,RATIO (RATIO: % of A, default 60)")
        .add("tab-size,T",     CmdOptions::UInt,   "tab size (default 4)")
        .add("font-family,f",  CmdOptions::String, "font family (default monospace)")
        .add("font-size,s",    CmdOptions::UInt,   "font size (default 12)")
        .add("start-line,S",   CmdOptions::UInt,   "first line shown (default 1)")
        .add("line-count,c",   CmdOptions::UInt,   "lines shown (default 100000)")
        .add("hex",            CmdOptions::NoArg,  "show text files as hex too (automatic for files with a NUL)")
        .add("hex-width",      CmdOptions::UInt,   "bytes on a line of a hex dump (1 to 256, default 16)")
        .add("display-lineno", CmdOptions::NoArg,  "line numbers of the display at the left")
        .add("enable-diplay-lineno", CmdOptions::NoArg, "the same as --display-lineno (gitlogdiff)")
        .add("disable-lineno", CmdOptions::NoArg,  "no line numbers of the files")
        .add("list,l",         CmdOptions::NoArg,  "only list the files that differ");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    auto & pos = opts.positional();
    if(pos.size() < 2) { return usage_error(cmd, sub, "give two revisions"); }
    try
    {
        gitdiff::Options go;
        go.a = pos[0];
        go.b = pos[1];
        for(size_t idx = 2; idx < pos.size(); idx ++) { go.filters.push_back(gitdiff::arg_to_utf8(pos[idx])); }
        if(opts.count("repo"))   { go.repo    = gitdiff::arg_to_utf8(opts["repo"].as<std::string>());   }
        if(opts.count("output")) { go.out_dir = gitdiff::arg_to_utf8(opts["output"].as<std::string>()); }
        if(opts.count("title"))  { go.title   = gitdiff::arg_to_utf8(opts["title"].as<std::string>()); go.has_title = true; }
        if(opts.count("font-family")) { go.font = gitdiff::arg_to_utf8(opts["font-family"].as<std::string>()); }
        std::string enc = opts.count("encoding") ? opts["encoding"].as<std::string>() : "UTF-8,CP932";
        std::smatch m;
        static const std::regex item("[^,]+");
        for(auto it = std::sregex_iterator(enc.begin(), enc.end(), item); it != std::sregex_iterator(); ++ it) { go.encodings.push_back(it->str()); }
        if(go.encodings.empty()) { return usage_error(cmd, sub, "no encoding"); }
        if(opts.count("width-size"))
        {
            static const std::regex w(R"(^([0-9]+)(?:,([0-9]+))?$)");
            auto s = opts["width-size"].as<std::string>();
            if(!std::regex_match(s, m, w)) { return usage_error(cmd, sub, "bad width: " + s); }
            go.width = std::stoul(m[1].str());
            if(m[2].matched) { go.ratio = std::stoul(m[2].str()); }
            if(100 < go.ratio) { return usage_error(cmd, sub, "bad ratio: " + s); }
        }
        if(opts.count("tab-size"))   { go.tab       = opts["tab-size"].as<unsigned int>();   }
        if(opts.count("font-size"))  { go.font_size = opts["font-size"].as<unsigned int>();  }
        if(opts.count("start-line")) { go.start     = opts["start-line"].as<unsigned int>(); }
        if(opts.count("line-count")) { go.count     = opts["line-count"].as<unsigned int>(); }
        if(opts.count("hex-width"))  { go.hex_width = opts["hex-width"].as<unsigned int>();  }
        go.hex = (0 < opts.count("hex"));
        if(0 == go.tab) { go.tab = 1; }
        go.disp_no = (0 < opts.count("display-lineno")) || (0 < opts.count("enable-diplay-lineno"));
        go.line_no = (0 == opts.count("disable-lineno"));
        go.list    = (0 < opts.count("list"));
        return gitdiff::run(go);
    }
    catch(const std::exception & exp)
    {
        std::cerr << exp.what() << std::endl;
        return 1;
    }
}

/* ---------------------------------------------------------------- version, help */
int sub_version(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    print_version("ekit");
    return 0;
}

int sub_license(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    CmdOptions opts("options");
    opts.add("third-party,t", CmdOptions::NoArg, "only the licenses of the software in ekit (THIRD-PARTY-NOTICES.txt)");
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    auto files = pack::decode(license_comp, license_comp_size, "license");
    bool first = true;
    for(auto & file : files)
    {
        if(opts.count("third-party") && ("LICENSE" == file.first)) { continue; }
        if(!first) { std::cout << std::endl; }
        std::cout << file.second;
        first = false;
    }
    return 0;
}

int sub_help(const std::string & cmd, const SubCommand & sub, int argc, char * argv[]);

const SubCommand sub_commands[] =
{
    { "mon",     "monitor", "[-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT...",
      "serial monitor: show the received data of the ports, send a line typed in (N:data to port N, quit to end)", sub_mon },
    { "send",    "",        "[-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT [DATA...]",
      "send DATA one by one and show the response (no DATA: send the lines typed in)", sub_send },
    { "xmodem",  "",        "send [-b 128|256|1024] PORT FILE | recv [-s] PORT FILE | -x DIR",
      "send / receive a file with XMODEM (ekit xmodem -h: options; -x DIR writes the script)", sub_xmodem },
    { "ymodem",  "",        "send [-b 128|256|1024] PORT FILE... | recv PORT [DIR] | -x DIR",
      "send / receive files with YMODEM (names and sizes; ekit ymodem -h: options)", sub_ymodem },
    { "hart",    "",        "mon [-c DEF].. [-l LOG] [-n COUNT] [-p N] PORT | decode [-c DEF].. [-n COUNT] [-p N] FILE...|-x HEX | check DEF... | -x DIR",
      "show the frames of a HART loop (a HART modem on PORT, 1200 bps; it only listens) or of a log, as hex or with the definitions of DEF", sub_hart },
    { "edit",    "",        "",
      "binary command editor (type help in it)", sub_edit },
    { "ports",   "comlist", "[--pipe | -a | --i2c | --spi] [--open-list] [REGEX...]",
      "list the serial ports (or named pipes, I2C buses, SPI devices) that match every REGEX", sub_ports },
    { "crc",     "",        "[-t crc16|crc8|crc32|sum|xsum] HEX...",
      "check code of hex data (default: MODBUS CRC16)", sub_crc },
    { "conv",    "",        "[-d] [-f FILE | -x HEX] FORMAT|/REGEX/|s/REGEX/TEXT/|p/REGEX/TEXT/|/REGEX/:FORMAT...",
      "hex data of each line (or -x) as values in FORMAT, e.g. conv -x 3F800000 F", sub_conv },
    { "bin",     "",        "[-a] FILE [ADDR:FORMAT[:COUNT] | ADDRh:FORMAT[:COUNT]...]",
      "binary file as values (no command: read the commands from the standard input until end)", sub_bin },
    { "csv",     "",        "[-f FILE] FORMAT [/REGEX/ | s/REGEX/TEXT/...]",
      "comma separated values of each line as hex data in FORMAT, e.g. echo 1,7.0 | csv bF", sub_csv },
    { "hex2bin", "",        "[-f FILE] OUTFILE",
      "write the hex data of the lines to a binary file", sub_hex2bin },
    { "gpio",    "",        "[-c CHIP] [-b up|down|off] [-t ms] [-n N] [--hold ms] chips | get PIN... | set PIN=VALUE... | wait PIN [rising|falling|both]",
      "GPIO (Linux): list the chips, read pins, drive pins, wait for edges", sub_gpio },
    { "i2c",     "",        "BUS scan | BUS,ADDRESS [w:]HEX|r:N...",
      "I2C (Linux): list the addresses that answer, or write / read in one transaction, e.g. i2c 1,0x50 0000 r:16", sub_i2c },
    { "spi",     "",        "[-s HZ] [-m MODE] DEVICE[,HZ][,modeN] HEX [r:N]|r:N...",
      "SPI (Linux): send each HEX and show the data received (HEX r:N: send, then read N bytes)", sub_spi },
    { "gitdiff", "",        "[-r REPO] [-e ENC,...] [-t TITLE] [-o DIR] [options] A B [REGEX...]",
      "diff of git revisions A and B as SVG files, one for each file (REGEX: only the paths that match one)", sub_gitdiff },
    { "qr",      "",        "TEXT",
      "QR code of TEXT as SVG", sub_qr },
    { "run",     "",        "[-g ms] [-t ms] [--timer2 ms] [--timer3 ms] SCRIPT[,SCRIPT...] [ARGS...]",
      "run mruby scripts (PACK.lz4 of ekit pack: its .rb files); ARGS (options too) are given to the script as Core.args", sub_run },
    { "pack",    "",        "PACK.lz4 FILE|DIR... | -l PACK | -x DIR PACK",
      "pack scripts into one LZ4 file for run (its .rb files run in the order of the names)", sub_pack },
    { "test",    "",        "[-l | -x DIR | -d DIR] [PORT_A [PORT_B]]",
      "self test in this binary (PORT_A: TX-RX loop back, PORT_A PORT_B: connected); -x DIR writes the scripts", sub_test },
    { "version", "",        "",
      "versions of ekit and the libraries", sub_version },
    { "license", "",        "[-t]",
      "the license of ekit (MIT) and of the software in it (-t: only those)", sub_license },
    { "help",    "",        "[SUBCOMMAND | misc]",
      "this help, the help of a sub command, or examples and the mruby test script (misc)", sub_help },
};

const SubCommand * find_sub(const std::string & name)
{
    for(auto & sub : sub_commands)
    {
        if((name == sub.name) || ((0 < std::strlen(sub.alias)) && (name == sub.alias))) { return &sub; }
    }
    return nullptr;
}

void print_help(const std::string & cmd)
{
    std::cout << "ekit Revision " << software_revision() << std::endl << std::endl;
    std::cout << "usage: " << cmd << " SUBCOMMAND [options] [arguments]" << std::endl << std::endl;
    std::cout << "sub commands:" << std::endl;
    for(auto & sub : sub_commands)
    {
        std::string head = sub.name;
        std::cout << "  " << head << std::string(10 - head.size(), ' ') << sub.summary;
        if(0 < std::strlen(sub.alias)) { std::cout << " (also: " << sub.alias << ")"; }
        std::cout << std::endl;
    }
    std::cout << std::endl;
    std::cout << "\"" << cmd << " help SUBCOMMAND\" or \"" << cmd << " SUBCOMMAND -h\" shows the options." << std::endl;
    std::cout << "Called as smon, it takes the command line of smon (smon -h)." << std::endl;
}

int sub_help(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    if(argc < 3)
    {
        print_help(cmd);
        return 0;
    }
    std::string name(argv[2]);
    if("misc" == name)
    {
        print_help_misc();
        return 0;
    }
    const SubCommand * target = find_sub(name);
    if(nullptr == target)
    {
        std::cerr << "unknown sub command: " << name << std::endl;
        return 1;
    }
    char * args[] = { argv[0], argv[2], const_cast<char *>("-h") };
    return target->run(cmd, *target, 3, args);
}

} /* namespace */

int ekit_main(int argc, char * argv[])
{
    std::string cmd = invoked_name(argv[0]);
    if((cmd != "ekit") && (cmd != "ek")) { cmd = "ekit"; }
    if(argc < 2)
    {
        print_help(cmd);
        return 1;
    }
    std::string name(argv[1]);
    if(("-h" == name) || ("--help" == name))    { name = "help";    }
    if(("-v" == name) || ("--version" == name)) { name = "version"; }
    const SubCommand * sub = find_sub(name);
    if(nullptr == sub)
    {
        std::cerr << "unknown sub command: " << name << std::endl;
        std::cerr << "\"" << cmd << " help\" lists the sub commands." << std::endl;
        return 1;
    }
    return sub->run(cmd, *sub, argc, argv);
}
