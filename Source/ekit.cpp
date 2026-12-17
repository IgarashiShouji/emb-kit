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
 * ports, crc, qr, version and help are done here.
 */

#include "embkit.hpp"
#include "ComList.hpp"
#include "PipeList.hpp"
#include "bin2format.hpp"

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
    opts.add("gap,g",  CmdOptions::UInt, "gap time out [ms] (default   30)")
        .add("timer,t", CmdOptions::UInt, "time out 1 [ms]  (default  300)")
        .add("timer2",  CmdOptions::UInt, "time out 2 [ms]  (default  500)")
        .add("timer3",  CmdOptions::UInt, "time out 3 [ms]  (default 1000)");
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
    if(!parse_options(opts, cmd, sub, argc, argv, true)) { return 0; }
    auto & pos = opts.positional();
    if(pos.empty()) { return usage_error(cmd, sub, "no script"); }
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
    if(!parse_options(opts, cmd, sub, argc, argv)) { return 0; }
    std::list<std::string> list;
    if(opts.count("pipe")) { PipeList pipes; list = pipes.ref(); }
    else                   { ComList  ports; list = ports.ref(); }
    std::vector<std::regex> regs;
    for(auto & arg : opts.positional()) { regs.push_back(std::regex(arg)); }
    for(auto & name : list)
    {
        bool match = true;
        for(auto & reg : regs)
        {
            if(!std::regex_search(name, reg)) { match = false; break; }
        }
        if(match) { std::cout << name << std::endl; }
    }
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

/* ---------------------------------------------------------------- version, help */
int sub_version(const std::string & cmd, const SubCommand & sub, int argc, char * argv[])
{
    print_version("ekit");
    return 0;
}

int sub_help(const std::string & cmd, const SubCommand & sub, int argc, char * argv[]);

const SubCommand sub_commands[] =
{
    { "mon",     "monitor", "[-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT...",
      "serial monitor: show the received data of the ports, send a line typed in (N:data to port N, quit to end)", sub_mon },
    { "send",    "",        "[-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT [DATA...]",
      "send DATA one by one and show the response (no DATA: send the lines typed in)", sub_send },
    { "edit",    "",        "",
      "binary command editor (type help in it)", sub_edit },
    { "ports",   "",        "[--pipe] [REGEX...]",
      "list the serial ports (or named pipes) that match every REGEX", sub_ports },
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
    { "qr",      "",        "TEXT",
      "QR code of TEXT as SVG", sub_qr },
    { "run",     "",        "[-g ms] [-t ms] [--timer2 ms] [--timer3 ms] SCRIPT[,SCRIPT...] [ARGS...]",
      "run mruby scripts; ARGS (options too) are given to the script as Core.args", sub_run },
    { "version", "",        "",
      "versions of ekit and the libraries", sub_version },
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
        std::cout << "  " << head << std::string(10 - head.size(), ' ') << sub.summary << std::endl;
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
