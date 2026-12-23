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
 *
 * Encrypted pack (ekit pack -k / -e; Monocypher):
 *   "EKP2"  kdf (1: Argon2id)  blocks (KiB of memory)  passes  lanes  salt[16]  nonce[24]  mac[16]  data
 *   data: the pack above ("EKP1" ...) encrypted with XChaCha20-Poly1305; the key is Argon2id of the
 *   password (UTF-8) and the salt; the 60 bytes before the mac are the additional data (checked too).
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

/* true if the data starts with the magic of an encrypted pack */
bool is_encrypted(const char * data, size_t size);

/* pack -> encrypted pack (a new salt and nonce each time) */
std::string encrypt(const std::string & data, const std::string & password);

/* encrypted pack -> pack; throws std::runtime_error with a wrong password or a broken file */
std::string decrypt(const char * data, size_t size, const std::string & password, const std::string & name = "pack");

/* the password of -k (ekit run / ekit pack); used before EKIT_PACK_KEY and the prompt */
void set_key(const std::string & password);

/* the password: -k, else the environment variable EKIT_PACK_KEY, else asked on the terminal (twice
   if again); throws std::runtime_error if there is none (no terminal) or it is empty */
std::string key(const std::string & name, bool again = false);

/* the OS parts (linux-api.cpp, mingw-api.cpp) */
bool random_bytes(void * buf, size_t size);                             /* false on an error */
bool read_password(const std::string & prompt, std::string & out);      /* not shown; false if no terminal */
std::string getenv_utf8(const char * name);                             /* "" if not set */

/* the ".lz4" extension (any case) */
bool has_pack_ext(const std::string & path);

/* the ".rb" extension (any case) */
bool is_script(const std::string & name);

}   /* namespace pack */

#endif
