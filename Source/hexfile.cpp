/**
 * embkit
 *
 * @file    hexfile.cpp
 * @brief   BinEdit: Intel HEX / Motorola S-record in and out, CRC32 of a range
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 *   BinEdit.hex(file [, base [, size [, fill]]])   read Intel HEX or S-record into one image
 *   BinEdit.hex_range(file)                        [lowest address, end address] of the data
 *   bin.to_ihex / bin.save_ihex(file, ...)         Intel HEX text
 *   bin.to_srec / bin.save_srec(file, ...)         S-record text
 *   bin.crc32([address, size [, crc]])             CRC32 (zlib): of a range, continued from crc
 *
 * The output is the same as objcopy -O ihex / -O srec (CRLF, extended segment address below
 * 1 MiB and extended linear address above, the start address record, S1/S2/S3 by the last
 * address, the file name in S0).
 */

#include "embkit.hpp"
#include <fstream>
#include <iterator>

namespace
{

/* ------------------------------------------------------------------ read */
struct Chunk
{
    uint64_t    addr;
    std::string data;
};

int hex_digit(char c)
{
    if(('0' <= c) && (c <= '9')) { return c - '0'; }
    if(('A' <= c) && (c <= 'F')) { return c - 'A' + 10; }
    if(('a' <= c) && (c <= 'f')) { return c - 'a' + 10; }
    return -1;
}

std::string where(const std::string & fname, size_t line)
{
    return fname + ":" + std::to_string(line) + ": ";
}

/* "0A1B..." -> bytes; false if not hex */
bool hex_bytes(const std::string & text, size_t pos, std::string & out)
{
    if(0 != ((text.size() - pos) % 2)) { return false; }
    out.clear();
    for(size_t idx = pos; idx < text.size(); idx += 2)
    {
        int hi = hex_digit(text[idx]);
        int lo = hex_digit(text[idx + 1]);
        if((hi < 0) || (lo < 0)) { return false; }
        out.push_back(static_cast<char>((hi << 4) | lo));
    }
    return true;
}

unsigned byte_at(const std::string & bytes, size_t idx) { return static_cast<unsigned char>(bytes[idx]); }

/* the data at addr: appended to the last chunk if it follows it */
void add_chunk(std::vector<Chunk> & chunks, uint64_t addr, const std::string & data)
{
    if(!chunks.empty() && ((chunks.back().addr + chunks.back().data.size()) == addr)) { chunks.back().data += data; }
    else                                                                             { chunks.push_back({ addr, data }); }
}

std::vector<Chunk> load_hex(const std::string & fname)
{
    std::ifstream fin(fname, std::ios::binary);
    if(!fin.is_open()) { throw std::runtime_error("hex: open error: " + fname); }
    std::string text((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
    std::vector<Chunk> chunks;
    uint64_t upper = 0;
    size_t   no    = 0;
    size_t   pos   = 0;
    while(pos < text.size())
    {
        auto end = text.find('\n', pos);
        if(std::string::npos == end) { end = text.size(); }
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        no ++;
        while(!line.empty() && std::isspace(static_cast<unsigned char>(line.back())))  { line.pop_back(); }
        while(!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) { line.erase(0, 1); }
        if(line.empty()) { continue; }
        std::string rec;
        if(':' == line[0])
        {
            if(!hex_bytes(line, 1, rec) || (rec.size() < 5) || (rec.size() != (byte_at(rec, 0) + 5u)))
            {
                throw std::runtime_error(where(fname, no) + "not an Intel HEX record");
            }
            unsigned sum = 0;
            for(auto c : rec) { sum += static_cast<unsigned char>(c); }
            if(0 != (sum & 0xFF)) { throw std::runtime_error(where(fname, no) + "checksum error"); }
            unsigned addr = (byte_at(rec, 1) << 8) | byte_at(rec, 2);
            unsigned type = byte_at(rec, 3);
            std::string data = rec.substr(4, byte_at(rec, 0));
            if(0 == type)      { add_chunk(chunks, upper + addr, data); }
            else if(1 == type) { break; }
            else if(2 == type) { upper = static_cast<uint64_t>((byte_at(rec, 4) << 8) | byte_at(rec, 5)) << 4;  }
            else if(4 == type) { upper = static_cast<uint64_t>((byte_at(rec, 4) << 8) | byte_at(rec, 5)) << 16; }
            else if((3 != type) && (5 != type)) { throw std::runtime_error(where(fname, no) + "unknown record type " + std::to_string(type)); }
        }
        else if(('S' == line[0]) && (2 <= line.size()) && ('0' <= line[1]) && (line[1] <= '9'))
        {
            unsigned type = line[1] - '0';
            if(!hex_bytes(line, 2, rec) || (rec.size() < 2) || (rec.size() != (byte_at(rec, 0) + 1u)))
            {
                throw std::runtime_error(where(fname, no) + "not an S-record");
            }
            unsigned sum = 0;
            for(auto c : rec) { sum += static_cast<unsigned char>(c); }
            if(0xFF != (sum & 0xFF)) { throw std::runtime_error(where(fname, no) + "checksum error"); }
            unsigned alen = (1 == type) ? 2 : ((2 == type) ? 3 : ((3 == type) ? 4 : 0));
            if(0 == alen) { continue; }     /* S0 header, S5/S6 count, S7/S8/S9 start address */
            if(rec.size() < (alen + 2)) { throw std::runtime_error(where(fname, no) + "not an S-record"); }
            uint64_t addr = 0;
            for(unsigned idx = 0; idx < alen; idx ++) { addr = (addr << 8) | byte_at(rec, 1 + idx); }
            add_chunk(chunks, addr, rec.substr(1 + alen, rec.size() - alen - 2));
        }
        else
        {
            throw std::runtime_error(where(fname, no) + "not Intel HEX or S-record");
        }
    }
    return chunks;
}

void range_of(const std::vector<Chunk> & chunks, uint64_t & lo, uint64_t & hi)
{
    lo = UINT64_MAX; hi = 0;
    for(auto & chunk : chunks)
    {
        if(chunk.data.empty()) { continue; }
        lo = std::min(lo, chunk.addr);
        hi = std::max(hi, chunk.addr + chunk.data.size());
    }
    if(hi <= lo) { lo = hi = 0; }
}

/* ------------------------------------------------------------------ write */
std::string hex2(unsigned value)
{
    static const char digits[] = "0123456789ABCDEF";
    std::string out;
    out.push_back(digits[(value >> 4) & 0xF]);
    out.push_back(digits[value & 0xF]);
    return out;
}

/* one record: head, the bytes as hex, the checksum, CRLF */
void record(std::string & out, const char * head, const std::string & bytes, bool srec)
{
    static const char digits[] = "0123456789ABCDEF";
    unsigned sum = 0;
    out += head;
    for(auto c : bytes)
    {
        unsigned val = static_cast<unsigned char>(c);
        sum += val;
        out.push_back(digits[val >> 4]);
        out.push_back(digits[val & 0xF]);
    }
    unsigned cs = srec ? (~sum & 0xFF) : ((0x100 - (sum & 0xFF)) & 0xFF);
    out.push_back(digits[cs >> 4]);
    out.push_back(digits[cs & 0xF]);
    out += "\r\n";
}

void put_be(std::string & out, uint64_t value, unsigned len)
{
    for(unsigned idx = 0; idx < len; idx ++) { out.push_back(static_cast<char>((value >> (8 * (len - 1 - idx))) & 0xFF)); }
}

std::string to_ihex(const unsigned char * data, size_t len, uint64_t base, unsigned width, uint64_t entry)
{
    if((width < 1) || (255 < width))       { throw std::runtime_error("ihex: width is 1 to 255"); }
    if(0x100000000ULL < (base + len))      { throw std::runtime_error("ihex: the data is over 4 GiB"); }
    std::string out;
    out.reserve(len * 2 + (len / width + 16) * 24);
    uint64_t seg = 0;   /* extended segment address (type 02, below 1 MiB) */
    uint64_t lin = 0;   /* extended linear address  (type 04)              */
    size_t pos = 0;
    while(pos < len)
    {
        uint64_t addr = base + pos;
        if(addr < 0x100000)
        {
            if((addr & 0xF0000) != seg)
            {
                seg = addr & 0xF0000;
                std::string rec = { 0x02, 0x00, 0x00, 0x02 };
                put_be(rec, seg >> 4, 2);
                record(out, ":", rec, false);
            }
        }
        else
        {
            if(0 != seg)    /* readers add the segment and the linear address: segment 0 first */
            {
                seg = 0;
                out += ":020000020000FC\r\n";
            }
            if((addr & 0xFFFF0000) != lin)
            {
                lin = addr & 0xFFFF0000;
                std::string rec = { 0x02, 0x00, 0x00, 0x04 };
                put_be(rec, lin >> 16, 2);
                record(out, ":", rec, false);
            }
        }
        size_t n = std::min<size_t>({ width, len - pos, static_cast<size_t>(0x10000 - (addr & 0xFFFF)) });
        std::string rec;
        rec.push_back(static_cast<char>(n));
        put_be(rec, addr & 0xFFFF, 2);
        rec.push_back(0x00);
        rec.append(reinterpret_cast<const char *>(&data[pos]), n);
        record(out, ":", rec, false);
        pos += n;
    }
    if(0 != entry)
    {
        std::string rec;
        if(entry < 0x100000) { rec = { 0x04, 0x00, 0x00, 0x03 }; put_be(rec, (entry >> 4) & 0xF000, 2); put_be(rec, entry & 0xFFFF, 2); }
        else                 { rec = { 0x04, 0x00, 0x00, 0x05 }; put_be(rec, entry & 0xFFFFFFFF, 4); }
        record(out, ":", rec, false);
    }
    out += ":00000001FF\r\n";
    return out;
}

std::string to_srec(const unsigned char * data, size_t len, uint64_t base, unsigned width, uint64_t entry, const std::string & header)
{
    uint64_t last = base + ((0 < len) ? (len - 1) : 0);
    if(0x100000000ULL <= last) { throw std::runtime_error("srec: the data is over 4 GiB"); }
    unsigned type = (last <= 0xFFFF) ? 1 : ((last <= 0xFFFFFF) ? 2 : 3);
    unsigned alen = type + 1;
    std::string type_text = "S" + std::to_string(type);
    if((width < 1) || ((255 - alen - 1) < width)) { throw std::runtime_error("srec: width is 1 to " + std::to_string(255 - alen - 1)); }
    std::string out;
    out.reserve(len * 2 + (len / width + 16) * 24);
    std::string rec;
    std::string head = header.substr(0, 252);
    rec.push_back(static_cast<char>(head.size() + 3));
    put_be(rec, 0, 2);
    rec += head;
    record(out, "S0", rec, true);
    size_t pos = 0;
    while(pos < len)
    {
        size_t n = std::min<size_t>(width, len - pos);
        rec.clear();
        rec.push_back(static_cast<char>(n + alen + 1));
        put_be(rec, base + pos, alen);
        rec.append(reinterpret_cast<const char *>(&data[pos]), n);
        record(out, type_text.c_str(), rec, true);
        pos += n;
    }
    rec.clear();
    rec.push_back(static_cast<char>(alen + 1));
    put_be(rec, entry & 0xFFFFFFFF, alen);
    record(out, ("S" + std::to_string(10 - type)).c_str(), rec, true);
    return out;
}

void save_text(const std::string & fname, const std::string & text)
{
    std::ofstream fout(fname, std::ios::binary | std::ios::trunc);
    if(!fout.is_open()) { throw std::runtime_error("write error: " + fname); }
    fout.write(text.data(), static_cast<std::streamsize>(text.size()));
    if(!fout) { throw std::runtime_error("write error: " + fname); }
}

/* ------------------------------------------------------------------ CRC32 */
uint32_t crc32_update(uint32_t crc, const unsigned char * data, size_t len)
{
    static uint32_t table[256];
    static bool     ready = false;
    if(!ready)
    {
        for(uint32_t idx = 0; idx < 256; idx ++)
        {
            uint32_t val = idx;
            for(int bit = 0; bit < 8; bit ++) { val = (val & 1) ? (0xEDB88320 ^ (val >> 1)) : (val >> 1); }
            table[idx] = val;
        }
        ready = true;
    }
    crc ^= 0xFFFFFFFF;
    for(size_t idx = 0; idx < len; idx ++) { crc = table[(crc ^ data[idx]) & 0xFF] ^ (crc >> 8); }
    return crc ^ 0xFFFFFFFF;
}

/* ------------------------------------------------------------------ mruby */
BinaryControl * bedit_of(mrb_state * mrb, mrb_value self)
{
    auto bedit = get_bedit_ptr(self);
    if(nullptr == bedit) { throw std::runtime_error("BinEdit: no data"); }
    return bedit;
}

std::string text_arg(mrb_state * mrb, mrb_value val, const char * name)
{
    if(!mrb_string_p(val)) { throw std::invalid_argument(std::string(name) + " is a String"); }
    return std::string(RSTRING_PTR(val), RSTRING_LEN(val));
}

uint64_t int_arg(mrb_value val, const char * name)
{
    if(!mrb_integer_p(val) || (mrb_integer(val) < 0)) { throw std::invalid_argument(std::string(name) + " is an Integer of 0 or more"); }
    return static_cast<uint64_t>(mrb_integer(val));
}

/* BinEdit.hex(file [, base [, size [, fill]]]): base nil = the lowest address, size nil = to the last data */
mrb_value mrb_bedit_hex(mrb_state * mrb, mrb_value klass)
{
    mrb_value file, base = mrb_nil_value(), size = mrb_nil_value(), fill = mrb_nil_value();
    mrb_get_args(mrb, "o|ooo", &file, &base, &size, &fill);
    std::string fname = text_arg(mrb, file, "file");
    auto chunks = load_hex(fname);
    uint64_t lo, hi;
    range_of(chunks, lo, hi);
    uint64_t start = mrb_nil_p(base) ? lo : int_arg(base, "base");
    uint64_t len   = mrb_nil_p(size) ? ((start < hi) ? (hi - start) : 0) : int_arg(size, "size");
    mrb_int  value = mrb_nil_p(fill) ? 0xFF : static_cast<mrb_int>(int_arg(fill, "fill") & 0xFF);
    if(0x40000000ULL < len) { throw std::runtime_error(fname + ": the image is over 1 GiB (give base and size)"); }
    mrb_value args[2] = { mrb_int_value(mrb, static_cast<mrb_int>(len)), mrb_int_value(mrb, value) };
    mrb_value obj = mrb_obj_new(mrb, mrb_class_ptr(klass), 2, args);
    auto bedit = bedit_of(mrb, obj);
    for(auto & chunk : chunks)
    {
        if(chunk.data.empty()) { continue; }
        if((chunk.addr < start) || ((start + len) < (chunk.addr + chunk.data.size())))
        {
            char text[96];
            snprintf(text, sizeof(text), ": data at 0x%08llX is outside 0x%08llX - 0x%08llX", static_cast<unsigned long long>(chunk.addr),
                     static_cast<unsigned long long>(start), static_cast<unsigned long long>(start + len));
            throw std::runtime_error(fname + text);
        }
        std::memcpy(bedit->ptr() + (chunk.addr - start), chunk.data.data(), chunk.data.size());
    }
    return obj;
}

/* BinEdit.hex_range(file): [lowest address, end address (next to the last data)] */
mrb_value mrb_bedit_hex_range(mrb_state * mrb, mrb_value klass)
{
    mrb_value file;
    mrb_get_args(mrb, "o", &file);
    auto chunks = load_hex(text_arg(mrb, file, "file"));
    uint64_t lo, hi;
    range_of(chunks, lo, hi);
    mrb_value list[2] = { mrb_int_value(mrb, static_cast<mrb_int>(lo)), mrb_int_value(mrb, static_cast<mrb_int>(hi)) };
    return mrb_ary_new_from_values(mrb, 2, list);
}

/* (base = 0, width = 16, entry = base) */
void out_args(mrb_value base, mrb_value width, mrb_value entry, uint64_t & b, unsigned & w, uint64_t & e)
{
    b = mrb_nil_p(base)  ? 0  : int_arg(base, "base");
    w = mrb_nil_p(width) ? 16 : static_cast<unsigned>(std::min<uint64_t>(int_arg(width, "width"), 1000));
    e = mrb_nil_p(entry) ? b  : int_arg(entry, "entry");
}

mrb_value mrb_bedit_to_ihex(mrb_state * mrb, mrb_value self)
{
    mrb_value base = mrb_nil_value(), width = mrb_nil_value(), entry = mrb_nil_value();
    mrb_get_args(mrb, "|ooo", &base, &width, &entry);
    uint64_t b, e; unsigned w;
    out_args(base, width, entry, b, w, e);
    auto bedit = bedit_of(mrb, self);
    auto text  = to_ihex(bedit->ptr(), bedit->size(), b, w, e);
    return mrb_str_new(mrb, text.data(), text.size());
}

mrb_value mrb_bedit_save_ihex(mrb_state * mrb, mrb_value self)
{
    mrb_value file, base = mrb_nil_value(), width = mrb_nil_value(), entry = mrb_nil_value();
    mrb_get_args(mrb, "o|ooo", &file, &base, &width, &entry);
    uint64_t b, e; unsigned w;
    out_args(base, width, entry, b, w, e);
    auto bedit = bedit_of(mrb, self);
    save_text(text_arg(mrb, file, "file"), to_ihex(bedit->ptr(), bedit->size(), b, w, e));
    return self;
}

mrb_value mrb_bedit_to_srec(mrb_state * mrb, mrb_value self)
{
    mrb_value base = mrb_nil_value(), width = mrb_nil_value(), entry = mrb_nil_value(), header = mrb_nil_value();
    mrb_get_args(mrb, "|oooo", &base, &width, &entry, &header);
    uint64_t b, e; unsigned w;
    out_args(base, width, entry, b, w, e);
    auto bedit = bedit_of(mrb, self);
    auto text  = to_srec(bedit->ptr(), bedit->size(), b, w, e, mrb_nil_p(header) ? "" : text_arg(mrb, header, "header"));
    return mrb_str_new(mrb, text.data(), text.size());
}

mrb_value mrb_bedit_save_srec(mrb_state * mrb, mrb_value self)
{
    mrb_value file, base = mrb_nil_value(), width = mrb_nil_value(), entry = mrb_nil_value(), header = mrb_nil_value();
    mrb_get_args(mrb, "o|oooo", &file, &base, &width, &entry, &header);
    uint64_t b, e; unsigned w;
    out_args(base, width, entry, b, w, e);
    std::string fname = text_arg(mrb, file, "file");
    auto bedit = bedit_of(mrb, self);
    save_text(fname, to_srec(bedit->ptr(), bedit->size(), b, w, e, mrb_nil_p(header) ? fname : text_arg(mrb, header, "header")));
    return self;
}

/* crc32, crc32(address, size), crc32(address, size, crc): crc is an Integer or a hex String */
mrb_value mrb_bedit_crc32(mrb_state * mrb, mrb_value self)
{
    mrb_value addr = mrb_nil_value(), size = mrb_nil_value(), crc = mrb_nil_value();
    mrb_int argc = mrb_get_args(mrb, "|ooo", &addr, &size, &crc);
    auto bedit = bedit_of(mrb, self);
    uint64_t a = 0, n = bedit->size();
    if(1 == argc) { throw std::invalid_argument("crc32(address, size [, crc])"); }
    if(2 <= argc) { a = int_arg(addr, "address"); n = int_arg(size, "size"); }
    if(bedit->size() < (a + n)) { throw std::out_of_range("crc32: the range is over the data (" + std::to_string(bedit->size()) + " bytes)"); }
    uint32_t init = 0;
    if(mrb_string_p(crc))       { init = static_cast<uint32_t>(std::stoul(text_arg(mrb, crc, "crc"), nullptr, 16)); }
    else if(!mrb_nil_p(crc))    { init = static_cast<uint32_t>(int_arg(crc, "crc")); }
    char text[9];
    snprintf(text, sizeof(text), "%08X", crc32_update(init, bedit->ptr() + a, static_cast<size_t>(n)));
    return mrb_str_new_cstr(mrb, text);
}

}   /* namespace */

void embkit_init_bedit_hex(mrb_state * mrb, struct RClass * bedit_class)
{
    mrb_define_class_method(mrb, bedit_class, "hex",       mrb_guard<mrb_bedit_hex>,       MRB_ARGS_ARG(1, 3));
    mrb_define_class_method(mrb, bedit_class, "hex_range", mrb_guard<mrb_bedit_hex_range>, MRB_ARGS_REQ(1)   );
    mrb_define_method(mrb, bedit_class, "to_ihex",   mrb_guard<mrb_bedit_to_ihex>,   MRB_ARGS_OPT(3)   );
    mrb_define_method(mrb, bedit_class, "save_ihex", mrb_guard<mrb_bedit_save_ihex>, MRB_ARGS_ARG(1, 3));
    mrb_define_method(mrb, bedit_class, "to_srec",   mrb_guard<mrb_bedit_to_srec>,   MRB_ARGS_OPT(4)   );
    mrb_define_method(mrb, bedit_class, "save_srec", mrb_guard<mrb_bedit_save_srec>, MRB_ARGS_ARG(1, 4));
    mrb_define_method(mrb, bedit_class, "crc32",     mrb_guard<mrb_bedit_crc32>,     MRB_ARGS_OPT(3)   );
}
