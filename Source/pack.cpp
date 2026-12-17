/**
 * embkit
 *
 * @file    pack.cpp
 * @brief   script pack: files in one LZ4 compressed archive (see pack.hpp)
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 */

#include "pack.hpp"
#include "lz4.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace pack
{

namespace
{

const char     magic[4] = { 'E', 'K', 'P', '1' };
const uint32_t size_max = 0x40000000;   /* 1 GiB of raw data */

uint32_t get_u32(const char * src)
{
    auto p = reinterpret_cast<const unsigned char *>(src);
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void put_u32(std::string & dst, uint32_t value)
{
    for(int idx = 0; idx < 4; idx ++) { dst.push_back(static_cast<char>((value >> (8 * idx)) & 0xFF)); }
}

std::string read_file(const std::filesystem::path & path)
{
    std::ifstream fin(path, std::ios::binary);
    if(!fin.is_open()) { throw std::runtime_error("pack: open error: " + path.string()); }
    return std::string((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
}

std::string slash(std::string name)
{
    std::replace(name.begin(), name.end(), '\\', '/');
    while(0 == name.compare(0, 2, "./")) { name.erase(0, 2); }
    return name;
}

bool has_ext(const std::string & path, const std::string & ext)
{
    if(path.size() < ext.size()) { return false; }
    std::string tail = path.substr(path.size() - ext.size());
    std::transform(tail.begin(), tail.end(), tail.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == tail;
}

void sort_files(Files & files)
{
    std::sort(files.begin(), files.end(), [](const File & a, const File & b) { return a.first < b.first; });
}

}   /* namespace */

bool is_pack(const char * data, size_t size)
{
    return (8 <= size) && (0 == std::memcmp(data, magic, sizeof(magic)));
}

bool has_pack_ext(const std::string & path) { return has_ext(path, ".lz4"); }
bool is_script(const std::string & name)    { return has_ext(name, ".rb");  }

std::string encode(Files files)
{
    sort_files(files);
    std::string raw;
    for(auto & file : files)
    {
        if(file.first.empty() || (std::string::npos != file.first.find('\0'))) { throw std::runtime_error("pack: bad file name: " + file.first); }
        raw += file.first;
        raw.push_back('\0');
        put_u32(raw, static_cast<uint32_t>(file.second.size()));
        raw += file.second;
        if(size_max < raw.size()) { throw std::runtime_error("pack: too large (1 GiB at most)"); }
    }
    int bound = LZ4_compressBound(static_cast<int>(raw.size()));
    std::string out(magic, sizeof(magic));
    put_u32(out, static_cast<uint32_t>(raw.size()));
    size_t head = out.size();
    out.resize(head + static_cast<size_t>(bound));
    int csize = raw.empty() ? 0 : LZ4_compress_default(raw.data(), &out[head], static_cast<int>(raw.size()), bound);
    if(!raw.empty() && (csize <= 0)) { throw std::runtime_error("pack: LZ4 compress error"); }
    out.resize(head + static_cast<size_t>(csize));
    return out;
}

Files decode(const char * data, size_t size, const std::string & name)
{
    if(!is_pack(data, size)) { throw std::runtime_error(name + ": not a script pack (make one with ekit pack)"); }
    uint32_t raw_size = get_u32(&data[4]);
    if(size_max < raw_size) { throw std::runtime_error(name + ": broken script pack"); }
    std::string raw(raw_size, '\0');
    if(0 < raw_size)
    {
        int len = LZ4_decompress_safe(&data[8], &raw[0], static_cast<int>(size - 8), static_cast<int>(raw_size));
        if(len != static_cast<int>(raw_size)) { throw std::runtime_error(name + ": broken script pack"); }
    }
    Files files;
    size_t pos = 0;
    while(pos < raw.size())
    {
        auto end = raw.find('\0', pos);
        if((std::string::npos == end) || (raw.size() < (end + 5))) { throw std::runtime_error(name + ": broken script pack"); }
        std::string fname = raw.substr(pos, end - pos);
        uint32_t fsize = get_u32(&raw[end + 1]);
        pos = end + 5;
        if((raw.size() - pos) < fsize) { throw std::runtime_error(name + ": broken script pack"); }
        files.emplace_back(fname, raw.substr(pos, fsize));
        pos += fsize;
    }
    sort_files(files);
    return files;
}

Files load(const std::string & path)
{
    auto data = read_file(path);
    return decode(data.data(), data.size(), path);
}

Files collect(const std::vector<std::string> & paths)
{
    namespace fs = std::filesystem;
    Files files;
    for(auto & arg : paths)
    {
        fs::path path(arg);
        if(fs::is_directory(path))
        {
            for(auto & entry : fs::recursive_directory_iterator(path))
            {
                if(!entry.is_regular_file()) { continue; }
                files.emplace_back(slash(fs::relative(entry.path(), path).generic_string()), read_file(entry.path()));
            }
        }
        else
        {
            files.emplace_back(slash(path.generic_string()), read_file(path));
        }
    }
    sort_files(files);
    for(size_t idx = 1; idx < files.size(); idx ++)
    {
        if(files[idx - 1].first == files[idx].first) { throw std::runtime_error("pack: the same name twice: " + files[idx].first); }
    }
    return files;
}

void extract(const std::string & dir, const Files & files, bool print)
{
    namespace fs = std::filesystem;
    for(auto & file : files)
    {
        fs::path name(file.first);
        if(name.is_absolute() || name.has_root_name() || name.has_root_directory() || (std::string::npos != file.first.find("..")))
        {
            throw std::runtime_error("pack: not written (outside DIR): " + file.first);
        }
        auto path = fs::path(dir) / name;
        if(path.has_parent_path()) { fs::create_directories(path.parent_path()); }
        std::ofstream fout(path, std::ios::binary | std::ios::trunc);
        if(!fout.is_open()) { throw std::runtime_error("pack: write error: " + path.string()); }
        fout.write(file.second.data(), static_cast<std::streamsize>(file.second.size()));
        if(!fout) { throw std::runtime_error("pack: write error: " + path.string()); }
        if(print) { std::cout << path.string() << std::endl; }
    }
}

}   /* namespace pack */
