/**
 * embkit
 *
 * @file    bin2format.cpp
 * @brief   bin2format of MyUtilities as ekit sub commands: conv, bin, csv, hex2bin
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * The converter is BinaryConverter of MyUtilities/bin2format.cpp (Revision 0.08.05), on the
 * classes of embkit (BinaryControl, CppRegexp, ClsValue: the PC side classes of MyUtilities, now
 * in embkit). Changes: no boost (the CSV line is split here), a '\r' at the end of a line is
 * removed, and an error is reported to the caller instead of printed.
 */

#include "embkit.hpp"
#include "bin2format.hpp"

namespace
{

/* the values of the format from the position of bin; the position moves after them */
std::vector<ClsValue> get_values(BinaryControl & bin, const std::string & fmt)
{
    std::list<ClsValue> list;
    bin.set_pos(bin.get(list, fmt, bin.ref_pos()));
    return std::vector<ClsValue>(list.begin(), list.end());
}

std::string dump_all(const BinaryControl & bin)
{
    std::string hex;
    bin.dump(0, bin.size(), hex);
    return hex;
}

/* csv: the fields of a line to the format, appended to bin (as MyUtilities bin2format: the spaces
   are removed; a field that is not a number is skipped for a number format). An empty field is 0;
   j / q / J / Q take the whole 64 bits (#11). */
void set_fields(BinaryControl & bin, const std::list<std::string> & fields, const std::string & fmt)
{
    static const std::string nums("-0123456789 ");
    static const std::string fnums("-0123456789. ");
    std::list<ClsValue> values;
    auto field = fields.begin();
    size_t field_no = 0;
    for(auto & item : BinaryControl::format_items(fmt))
    {
        if(fields.end() == field) { break; }
        if((item.len < 0) && (std::string::npos != std::string("aAhH").find(item.ch)))
        {
            throw std::invalid_argument(std::string("no length after '") + item.ch + "' in the format: " + fmt);
        }
        std::string str;
        for(auto ch : *(field ++)) { if(' ' != ch) { str += ch; } }
        field_no ++;
        bool num   = (std::string::npos == str.find_first_not_of(nums));
        bool fnum  = (("nan" == str) || (std::string::npos == str.find_first_not_of(fnums)));
        ClsValue v(str);
        try
        {
            switch(item.ch)
            {
            case 'c':           values.push_back(num ? ClsValue(v.int8())     : ClsValue()); break;
            case 'b':           values.push_back(num ? ClsValue(v.uint8())    : ClsValue()); break;
            case 's': case 'S': values.push_back(num ? ClsValue(v.int16())    : ClsValue()); break;
            case 'w': case 'W': values.push_back(num ? ClsValue(v.uint16())   : ClsValue()); break;
            case 'i': case 'I': values.push_back(num ? ClsValue(v.int32())    : ClsValue()); break;
            case 'd': case 'D': values.push_back(num ? ClsValue(v.uint32())   : ClsValue()); break;
            case 'j': case 'J': values.push_back(num ? ClsValue(v.int64())    : ClsValue()); break;
            case 'q': case 'Q': values.push_back(num ? ClsValue(v.uint64())   : ClsValue()); break;
            case 'f': case 'F': values.push_back(fnum ? ClsValue(v.v_float())  : ClsValue()); break;
            case 'v': case 'V': values.push_back(fnum ? ClsValue(v.v_double()) : ClsValue()); break;
            case 'a': case 'A': values.push_back(v); break;
            case 'h': case 'H':
                {
                    /* hex text to bytes (a digit without its pair is dropped), N bytes filled with 0 */
                    BinaryControl bytes(str);
                    bytes.resize(item.len);
                    std::string hex;
                    bytes.dump(0, bytes.size(), hex);
                    values.push_back(ClsValue(hex));
                }
                break;
            }
        }
        catch(const std::out_of_range &)
        {
            throw std::invalid_argument("value out of range in the field " + std::to_string(field_no) + ": " + str);
        }
        catch(const std::invalid_argument &)
        {
            throw std::invalid_argument("not a number in the field " + std::to_string(field_no) + ": " + str);
        }
    }
    bin.set(bin.size(), fmt, values);
}

/* the addresses of an address pattern (hex digits, [..] ranges, . = any digit, {N} repeat), as
   BinaryControl::toAddressList of MyUtilities */
std::list<size_t> to_address_list(std::string & addr)
{
    uint16_t v_temp = 0;
    std::list<uint16_t> list_bit;
    uint8_t state = 0, last = 0;
    size_t cnt = 0;
    auto act_0   = [&]() { v_temp = 0x0001; list_bit.push_back(v_temp); };
    auto act_1   = [&]() { v_temp = 0x0002; list_bit.push_back(v_temp); };
    auto act_2   = [&]() { v_temp = 0x0004; list_bit.push_back(v_temp); };
    auto act_3   = [&]() { v_temp = 0x0008; list_bit.push_back(v_temp); };
    auto act_4   = [&]() { v_temp = 0x0010; list_bit.push_back(v_temp); };
    auto act_5   = [&]() { v_temp = 0x0020; list_bit.push_back(v_temp); };
    auto act_6   = [&]() { v_temp = 0x0040; list_bit.push_back(v_temp); };
    auto act_7   = [&]() { v_temp = 0x0080; list_bit.push_back(v_temp); };
    auto act_8   = [&]() { v_temp = 0x0100; list_bit.push_back(v_temp); };
    auto act_9   = [&]() { v_temp = 0x0200; list_bit.push_back(v_temp); };
    auto act_A   = [&]() { v_temp = 0x0400; list_bit.push_back(v_temp); };
    auto act_B   = [&]() { v_temp = 0x0800; list_bit.push_back(v_temp); };
    auto act_C   = [&]() { v_temp = 0x1000; list_bit.push_back(v_temp); };
    auto act_D   = [&]() { v_temp = 0x2000; list_bit.push_back(v_temp); };
    auto act_E   = [&]() { v_temp = 0x4000; list_bit.push_back(v_temp); };
    auto act_F   = [&]() { v_temp = 0x8000; list_bit.push_back(v_temp); };
    auto act_dot = [&]() { v_temp = 0xffff; list_bit.push_back(v_temp); };
    auto act_mul = [&]() { v_temp = 0; state = 1; };
    auto act_cnt = [&]() { state = 2; cnt = 0; };
    std::map<char, std::function<void()>> act =
    {
        {'0', act_0}, {'1', act_1}, {'2', act_2}, {'3', act_3}, {'4', act_4}, {'5', act_5}, {'6', act_6}, {'7', act_7}, {'8', act_8}, {'9', act_9},
        {'A', act_A}, {'B', act_B}, {'C', act_C}, {'D', act_D}, {'E', act_E}, {'F', act_F},
        {'a', act_A}, {'b', act_B}, {'c', act_C}, {'d', act_D}, {'e', act_E}, {'f', act_F},
        {'.', act_dot}, {'[', act_mul}, {'{', act_cnt}
    };

    auto act1_0   = [&]() { v_temp |= 0x0001;  last =  0; };
    auto act1_1   = [&]() { v_temp |= 0x0002; if(0x80&last) { for(auto n=last&0x0f; n< 1; n++) { v_temp |= (0x0001<<n); } }; last =  1; };
    auto act1_2   = [&]() { v_temp |= 0x0004; if(0x80&last) { for(auto n=last&0x0f; n< 2; n++) { v_temp |= (0x0001<<n); } }; last =  2; };
    auto act1_3   = [&]() { v_temp |= 0x0008; if(0x80&last) { for(auto n=last&0x0f; n< 3; n++) { v_temp |= (0x0001<<n); } }; last =  3; };
    auto act1_4   = [&]() { v_temp |= 0x0010; if(0x80&last) { for(auto n=last&0x0f; n< 4; n++) { v_temp |= (0x0001<<n); } }; last =  4; };
    auto act1_5   = [&]() { v_temp |= 0x0020; if(0x80&last) { for(auto n=last&0x0f; n< 5; n++) { v_temp |= (0x0001<<n); } }; last =  5; };
    auto act1_6   = [&]() { v_temp |= 0x0040; if(0x80&last) { for(auto n=last&0x0f; n< 6; n++) { v_temp |= (0x0001<<n); } }; last =  6; };
    auto act1_7   = [&]() { v_temp |= 0x0080; if(0x80&last) { for(auto n=last&0x0f; n< 7; n++) { v_temp |= (0x0001<<n); } }; last =  7; };
    auto act1_8   = [&]() { v_temp |= 0x0100; if(0x80&last) { for(auto n=last&0x0f; n< 8; n++) { v_temp |= (0x0001<<n); } }; last =  8; };
    auto act1_9   = [&]() { v_temp |= 0x0200; if(0x80&last) { for(auto n=last&0x0f; n< 9; n++) { v_temp |= (0x0001<<n); } }; last =  9; };
    auto act1_A   = [&]() { v_temp |= 0x0400; if(0x80&last) { for(auto n=last&0x0f; n<10; n++) { v_temp |= (0x0001<<n); } }; last = 10; };
    auto act1_B   = [&]() { v_temp |= 0x0800; if(0x80&last) { for(auto n=last&0x0f; n<11; n++) { v_temp |= (0x0001<<n); } }; last = 11; };
    auto act1_C   = [&]() { v_temp |= 0x1000; if(0x80&last) { for(auto n=last&0x0f; n<12; n++) { v_temp |= (0x0001<<n); } }; last = 12; };
    auto act1_D   = [&]() { v_temp |= 0x2000; if(0x80&last) { for(auto n=last&0x0f; n<13; n++) { v_temp |= (0x0001<<n); } }; last = 13; };
    auto act1_E   = [&]() { v_temp |= 0x4000; if(0x80&last) { for(auto n=last&0x0f; n<14; n++) { v_temp |= (0x0001<<n); } }; last = 14; };
    auto act1_F   = [&]() { v_temp |= 0x8000; if(0x80&last) { for(auto n=last&0x0f; n<15; n++) { v_temp |= (0x0001<<n); } }; last = 15; };
    auto act1_huf = [&]() { last |= 0x80; };
    auto act1_end = [&]() { list_bit.push_back(v_temp); state = 0; };
    std::map<char, std::function<void()>> act1 =
    {
        {'0', act1_0}, {'1', act1_1}, {'2', act1_2}, {'3', act1_3}, {'4', act1_4}, {'5', act1_5}, {'6', act1_6}, {'7', act1_7}, {'8', act1_8}, {'9', act1_9},
        {'A', act1_A}, {'B', act1_B}, {'C', act1_C}, {'D', act1_D}, {'E', act1_E}, {'F', act1_F},
        {'a', act1_A}, {'b', act1_B}, {'c', act1_C}, {'d', act1_D}, {'e', act1_E}, {'f', act1_F},
        {'-', act1_huf}, {']', act1_end},
    };

    auto act2_0   = [&]() { cnt = (cnt * 10) + 0; };
    auto act2_1   = [&]() { cnt = (cnt * 10) + 1; };
    auto act2_2   = [&]() { cnt = (cnt * 10) + 2; };
    auto act2_3   = [&]() { cnt = (cnt * 10) + 3; };
    auto act2_4   = [&]() { cnt = (cnt * 10) + 4; };
    auto act2_5   = [&]() { cnt = (cnt * 10) + 5; };
    auto act2_6   = [&]() { cnt = (cnt * 10) + 6; };
    auto act2_7   = [&]() { cnt = (cnt * 10) + 7; };
    auto act2_8   = [&]() { cnt = (cnt * 10) + 8; };
    auto act2_9   = [&]() { cnt = (cnt * 10) + 9; };
    auto act2_end = [&]() { for(size_t n=1; n<cnt; n++) { list_bit.push_back(v_temp); }; state = 0; };
    std::map<char, std::function<void()>> act2 = { {'0', act2_0}, {'1', act2_1}, {'2', act2_2}, {'3', act2_3}, {'4', act2_4}, {'5', act2_5}, {'6', act2_6}, {'7', act2_7}, {'8', act2_8}, {'9', act2_9}, {'}', act2_end} };

    auto state_0 = [&](char & ch) { if(0 < act.count(ch))  { (act[ch])(); } };
    auto state_1 = [&](char & ch) { if(0 < act1.count(ch)) { (act1[ch])(); } };
    auto state_2 = [&](char & ch) { if(0 < act2.count(ch)) { (act2[ch])(); } };
    std::vector<std::function<void(char & ch)>> act_state = { state_0, state_1, state_2 };
    for(auto & ch : addr)
    {
        if(state < act_state.size()) { (act_state[state])(ch); }
        else                         { break; }
    }
    std::list<size_t> list_addr({0});
    for(auto bit : list_bit)
    {
        std::list<uint16_t> vlist;
        for(auto n = 0; (n < 16) && (0!=bit); n ++)
        {
            uint16_t mask = 0x0001 << n;
            if(bit & mask) { vlist.push_back(n);  bit &= ~mask; } }
        std::list<size_t> temp;
        for(auto & addr : list_addr) { for(auto v : vlist) { temp.push_back((addr*16)+v); } }
        list_addr.swap(temp);
    }
    return list_addr;
}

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
                    std::string hex = dump_all(bin);
                    if(std::regex_search(hex, cmd.reg))
                    {
                        f_print = false;
                        if(f_dump) { std::cout << ", "; }
                        if(f_print_csv) { std::cout << ", "; }
                        print(get_values(bin, cmd.str));
                        f_print_csv = true;
                    }
            },
            /* 4: default   */ [&](ArgItem & cmd)
            {
                    f_print = false;
                    if(f_dump) { std::cout << ", "; }
                    if(f_print_csv) { std::cout << ", "; }
                    print(get_values(bin, cmd.str));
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
            if(f_dump) { std::cout << dump_all(bin); f_print = false; }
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
        std::string name(fname);
        BinaryControl temp;
        temp.loadBinaryFile(name);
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

            /* 2: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr = to_address_list(addr); fmt  = reg_cmd.replace(idx, str, "$2"); },
            /* 3: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr = to_address_list(addr); fmt  = reg_cmd.replace(idx, str, "$2"); auto n(reg_cmd.replace(idx, str, "$3")); count = stoi(n); },

            /* 4: */ [&]() { list_addr.push_back(0);                                                      find = reg_cmd.replace(idx, str, "$1"); fmt = reg_cmd.replace(idx, str, "$2"); },
            /* 5: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr.push_back(stoi(addr));     find = reg_cmd.replace(idx, str, "$2"); fmt = reg_cmd.replace(idx, str, "$3"); },
            /* 6: */ [&]() { addr = reg_cmd.replace(idx, str, "$1"); list_addr = to_address_list(addr); find = reg_cmd.replace(idx, str, "$2"); fmt = reg_cmd.replace(idx, str, "$3"); }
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
                        if(f_addr) { std::printf("%08lX: ", static_cast<unsigned long>(bin.ref_pos())); }
                        print(get_values(bin, fmt));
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
                set_fields(bin, split_csv(str), cmd.str);
                std::cout << dump_all(bin);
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
        bin.cat(temp);
    }
    bool output(const std::string & fname)
    {
        std::ofstream ofs(fname, std::ios::binary);
        if(!ofs) { return false; }
        ofs.write(reinterpret_cast<const char *>(bin.ptr()), bin.size());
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
