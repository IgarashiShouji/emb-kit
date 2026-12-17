/**
 * embkit
 *
 * @file    pack.hpp
 * @brief   script pack: files in one LZ4 compressed archive (ekit pack, ekit run FILE.lz4, ekit test)
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * Format (all numbers uint32 little endian):
 *   "EKP1"  raw size  LZ4 block of the raw data
 *   raw data: { name '\0'  size  data } for each file; names use '/' and are sorted
 * tools/lz4pack.c -a writes the same format (the self test in the binary).
 */

#ifndef PACK_HPP_
#define PACK_HPP_

#include <string>
#include <utility>
#include <vector>

namespace pack
{

using File  = std::pair<std::string, std::string>;     /* name, data */
using Files = std::vector<File>;

/* true if the data starts with the pack magic */
bool is_pack(const char * data, size_t size);

/* files -> pack (sorted by name) */
std::string encode(Files files);

/* pack -> files sorted by name; throws std::runtime_error if it is not a pack or is broken */
Files decode(const char * data, size_t size, const std::string & name = "pack");

/* read a pack file */
Files load(const std::string & path);

/* the files to pack: a file with the name as given, a directory as its files (names relative to it) */
Files collect(const std::vector<std::string> & paths);

/* write the files under dir; prints each path if print */
void extract(const std::string & dir, const Files & files, bool print);

/* the ".lz4" extension (any case) */
bool has_pack_ext(const std::string & path);

/* the ".rb" extension (any case) */
bool is_script(const std::string & name);

}   /* namespace pack */

#endif
