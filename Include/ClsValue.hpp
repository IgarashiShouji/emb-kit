/**
 * embkit
 *
 * @file    ClsValue.hpp
 * @brief   a typed value (8/16/32/64 bit integers, float, double, text) and its text form
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 *
 * From MyUtilities/CppUtilities.hpp (76d1095). The PC side classes of MyUtilities (ClsValue,
 * BinaryControl, CppRegexp) belong to embkit now: MyUtilities is kept for the embedded targets.
 * The values of BinaryControl::get() are ClsValue; str() is the text of "ekit conv" and "ekit bin".
 */

#ifndef EMBKIT_CLSVALUE_HPP_
#define EMBKIT_CLSVALUE_HPP_

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

/**
 * Value Continer
 */
class ClsValue
{
public:
    enum Type_v
    {
        /* 8 byte data */
        type_uint64,
        type_int64,
        type_double,

        /* 4 byte data */
        type_uint32,
        type_int32,
        type_float,

        /* 2 byte data */
        type_uint16,
        type_int16,

        /* 1 byte data */
        type_uint8,
        type_int8,
        type_char,

        /* string data */
        type_str,

        /* unkown data */
        type_none
    };
    union vData
    {
        uint8_t         uint8;
        int8_t          int8;
        uint16_t        uint16;
        int16_t         int16;
        uint32_t        uint32;
        int32_t         int32;
        uint64_t        uint64;
        int64_t         int64;
        float           v_float;
        double          v_double;
        char            ch;

        unsigned int    data;
        signed int      value;
        uint8_t         buff[sizeof(double)];
    };
private:
    Type_v      type;
    vData       data;
    std::string dstr;
    static inline uint64_t str_to_uint64(const std::string & str);
public:
    inline ClsValue(void)                  : type(type_none),   dstr("") { data.data     = 0;   }
    inline ClsValue(const std::string & s) : type(type_str) ,   dstr(s)  { data.data     = 0;   }
    inline ClsValue(const char * s)        : type(type_str) ,   dstr(s)  { data.data     = 0;   }
    inline ClsValue(char val)              : type(type_char),   dstr("") { data.ch       = val; }
    inline ClsValue(uint8_t val)           : type(type_uint8),  dstr("") { data.uint8    = val; }
    inline ClsValue(int8_t val)            : type(type_int8),   dstr("") { data.int8     = val; }
    inline ClsValue(uint16_t val)          : type(type_uint16), dstr("") { data.uint16   = val; }
    inline ClsValue(int16_t val)           : type(type_int16),  dstr("") { data.int16    = val; }
    inline ClsValue(uint32_t val)          : type(type_uint32), dstr("") { data.uint32   = val; }
    inline ClsValue(int32_t val)           : type(type_int32),  dstr("") { data.int32    = val; }
    inline ClsValue(uint64_t val)          : type(type_uint64), dstr("") { data.uint64   = val; }
    inline ClsValue(int64_t val)           : type(type_int64),  dstr("") { data.int64    = val; }
    inline ClsValue(float val)             : type(type_float),  dstr("") { data.v_float  = val; }
    inline ClsValue(double val)            : type(type_double), dstr("") { data.v_double = val; }

    inline ClsValue & operator = (ClsValue & src)   { type = src.type; data = src.data; dstr = src.dstr; return *this; }
    inline ClsValue & operator = (std::string & s)  { type = type_str;    dstr          = s;             return *this; }
    inline ClsValue & operator = (const char * s)   { type = type_str;    dstr          = s;             return *this; }
    inline ClsValue & operator = (uint8_t val)      { type = type_uint8;  data.uint8    = val;           return *this; }
    inline ClsValue & operator = (int8_t val)       { type = type_int8;   data.int8     = val;           return *this; }
    inline ClsValue & operator = (uint16_t val)     { type = type_uint16; data.uint16   = val;           return *this; }
    inline ClsValue & operator = (int16_t val)      { type = type_int16;  data.int16    = val;           return *this; }
    inline ClsValue & operator = (uint32_t val)     { type = type_uint32; data.uint32   = val;           return *this; }
    inline ClsValue & operator = (int32_t val)      { type = type_int32;  data.int32    = val;           return *this; }
    inline ClsValue & operator = (uint64_t val)     { type = type_uint64; data.uint64   = val;           return *this; }
    inline ClsValue & operator = (int64_t val)      { type = type_int64;  data.int64    = val;           return *this; }
    inline ClsValue & operator = (float val)        { type = type_float;  data.v_float  = val;           return *this; }
    inline ClsValue & operator = (double val)       { type = type_double; data.v_double = val;           return *this; }
    inline ClsValue & operator = (char val)         { type = type_char;   data.ch       = val;           return *this; }

    inline bool operator == (std::string & s)  const { return (dstr == s);              }
    inline bool operator == (const char * s)   const { return (dstr == s);              }
    inline bool operator == (uint8_t val)      const { return (val  == data.uint8    ); }
    inline bool operator == (int8_t val)       const { return (val  == data.int8     ); }
    inline bool operator == (uint16_t val)     const { return (val  == data.uint16   ); }
    inline bool operator == (int16_t val)      const { return (val  == data.int16    ); }
    inline bool operator == (uint32_t val)     const { return (val  == data.uint32   ); }
    inline bool operator == (int32_t val)      const { return (val  == data.int32    ); }
    inline bool operator == (uint64_t val)     const { return (val  == data.uint64   ); }
    inline bool operator == (int64_t val)      const { return (val  == data.int64    ); }
    inline bool operator == (float val)        const { return (val  == data.v_float  ); }
    inline bool operator == (double val)       const { return (val  == data.v_double ); }
    inline bool operator == (char val)         const { return (val  == data.ch       ); }
    inline bool operator == (ClsValue & src)   const;

    inline bool operator != (std::string & s)  const { return (dstr != s);              }
    inline bool operator != (const char * s)   const { return (dstr != s);              }
    inline bool operator != (uint8_t val)      const { return (val  != data.uint8    ); }
    inline bool operator != (int8_t val)       const { return (val  != data.int8     ); }
    inline bool operator != (uint16_t val)     const { return (val  != data.uint16   ); }
    inline bool operator != (int16_t val)      const { return (val  != data.int16    ); }
    inline bool operator != (uint32_t val)     const { return (val  != data.uint32   ); }
    inline bool operator != (int32_t val)      const { return (val  != data.int32    ); }
    inline bool operator != (uint64_t val)     const { return (val  != data.uint64   ); }
    inline bool operator != (int64_t val)      const { return (val  != data.int64    ); }
    inline bool operator != (float val)        const { return (val  != data.v_float  ); }
    inline bool operator != (double val)       const { return (val  != data.v_double ); }
    inline bool operator != (char val)         const { return (val  != data.ch       ); }
    inline bool operator != (ClsValue & src)   const;

    inline size_t           size(void)      const;
    inline ClsValue::Type_v get_type(void)  const   { return type; }
    inline ClsValue::vData  get(void)       const   { return data; }
    inline std::string      get_str(void)   const   { return dstr; }

    inline uint8_t * buff(void)                     { return &(data.buff[0]); }
    inline size_t set_data(    Type_v type, const uint8_t * buff, size_t size=0);
    inline size_t set_data_big(Type_v type, const uint8_t * buff, size_t size=0);

    inline size_t           get_data(    uint8_t * dst, size_t sz=0) const;
    inline size_t           get_data_big(uint8_t * dst, size_t sz=0) const;
    inline uint64_t         uint64(void)    const;
    inline int64_t          int64(void)     const;
    inline uint32_t         uint32(void)    const;
    inline int32_t          int32(void)     const;
    inline uint16_t         uint16(void)    const;
    inline int16_t          int16(void)     const;
    inline uint8_t          uint8(void)     const;
    inline int8_t           int8(void)      const;
    inline char             ch(void)        const;
    inline double           v_double(void)  const;
    inline float            v_float(void)   const;
    inline float            value(void)     const;
    inline std::string      str()           const;
};
inline bool ClsValue::operator == (ClsValue & src)   const
{
    if(type != src.type) { return false; }
    switch(type)
    {
    case type_uint64:   return (data.uint64   == src.data.uint64  );
    case type_int64:    return (data.int64    == src.data.int64   );
    case type_double:   return (data.v_double == src.data.v_double);
    case type_uint32:   return (data.uint32   == src.data.uint32  );
    case type_int32:    return (data.int32    == src.data.int32   );
    case type_float:    return (data.v_float  == src.data.v_float );
    case type_uint16:   return (data.uint16   == src.data.uint16  );
    case type_int16:    return (data.int16    == src.data.int16   );
    case type_uint8:    return (data.uint8    == src.data.uint8   );
    case type_int8:     return (data.int8     == src.data.int8    );
    case type_char:     return (data.ch       == src.data.ch      );
    case type_str:      return (dstr          == src.dstr         );
    case type_none:
    default:            break;
    }
}
inline bool ClsValue::operator != (ClsValue & src)   const
{
    if(type != src.type) { return false; }
    switch(type)
    {
    case type_uint64:   return (data.uint64   != src.data.uint64  );
    case type_int64:    return (data.int64    != src.data.int64   );
    case type_double:   return (data.v_double != src.data.v_double);
    case type_uint32:   return (data.uint32   != src.data.uint32  );
    case type_int32:    return (data.int32    != src.data.int32   );
    case type_float:    return (data.v_float  != src.data.v_float );
    case type_uint16:   return (data.uint16   != src.data.uint16  );
    case type_int16:    return (data.int16    != src.data.int16   );
    case type_uint8:    return (data.uint8    != src.data.uint8   );
    case type_int8:     return (data.int8     != src.data.int8    );
    case type_char:     return (data.ch       != src.data.ch      );
    case type_str:      return (dstr          != src.dstr         );
    case type_none:
    default:            break;
    }
}
inline size_t ClsValue::size(void) const
{
    switch(type)
    {
    case type_uint64:   return sizeof(data.uint64);
    case type_int64:    return sizeof(data.int64);
    case type_double:   return sizeof(data.v_double);

    case type_uint32:   return sizeof(data.uint32);
    case type_int32:    return sizeof(data.int32);
    case type_float:    return sizeof(data.v_float);

    case type_uint16:   return sizeof(data.uint16);
    case type_int16:    return sizeof(data.int16);

    case type_uint8:    return sizeof(data.uint8);
    case type_int8:     return sizeof(data.int8);
    case type_char:     return sizeof(data.ch);

    case type_str:      return dstr.size();
    case type_none:
    default:            break;
    }
    return 0;
}
inline size_t ClsValue::set_data(Type_v type, const uint8_t * buff, size_t size)
{
    this->type = type;
    switch(type)
    {
    case type_uint64:   case type_int64:    case type_double:   size=8; std::memcpy(&(data.buff[0]), &(buff[0]), size); break;
    case type_uint32:   case type_int32:    case type_float:    size=4; std::memcpy(&(data.buff[0]), &(buff[0]), size); break;
    case type_uint16:   case type_int16:                        size=2; data.buff[0] = buff[0]; data.buff[1] = buff[1]; break;
    case type_uint8:    case type_int8:     case type_char:     size=1; data.buff[0] = buff[0];                         break;
    case type_str:
        {
            std::vector<char> buff_str(size+1);
            std::memcpy(&(buff_str[0]), &(buff[0]), size);
            buff_str[size] = '\0';
            dstr = &(buff_str[0]);
        }
        break;
    case type_none:
    default:
        break;
    }
    return size;
}
inline size_t ClsValue::set_data_big(Type_v type, const uint8_t * buff, size_t size)
{
    this->type = type;
    switch(type)
    {
    case type_uint64:   case type_int64:    case type_double: size=8; data.buff[0] = buff[7]; data.buff[1] = buff[6];
                                                                      data.buff[2] = buff[5]; data.buff[3] = buff[4];
                                                                      data.buff[4] = buff[3]; data.buff[5] = buff[2];
                                                                      data.buff[6] = buff[1]; data.buff[7] = buff[0]; break;
    case type_uint32:   case type_int32:    case type_float:  size=4; data.buff[0] = buff[3]; data.buff[1] = buff[2];
                                                                      data.buff[2] = buff[1]; data.buff[3] = buff[0]; break;
    case type_uint16:   case type_int16:                      size=2; data.buff[0] = buff[1]; data.buff[1] = buff[0]; break;
    case type_uint8:    case type_int8:     case type_char:   size=1; data.buff[0] = buff[0]; break;
    case type_str:
        {
            std::vector<char> buff_str(size+1);
            for(size_t idx = 0, top = size-1; idx < size; idx ++)
            {
                buff_str[idx] = buff[top - idx];
            };
            buff_str[size] = '\0';
            dstr = &(buff_str[0]);
        }
        break;
    case type_none:
    default:
        break;
    }
    return size;
}
inline size_t ClsValue::get_data(uint8_t * dst, size_t sz) const
{
    size_t len = size();
    sz = (sz == 0 ? len : (len < sz ? len : sz));
    if(type == type_str) { std::memcpy(dst, dstr.c_str(), sz); }
    else                 { std::memcpy(dst, data.buff,   sz); }
    return sz;
}
inline size_t ClsValue::get_data_big(uint8_t * dst, size_t sz) const
{
    size_t len = size();
    sz = (sz == 0 ? len : (len < sz ? len : sz));
    if(type != type_str) { const uint8_t * src = &(data.buff[0]); for(size_t idx=0, top=sz-1; idx<sz; idx++){ dst[top-idx] = src[idx]; } }
    else
    {
        const char * src = dstr.c_str();
        for(size_t idx = 0, top = sz-1; idx < sz; idx ++)
        {
            dst[top - idx] = src[idx];
        }
    }
    return sz;
}
/* a decimal integer text to 64 bits: "-" first: int64 (stoll), else uint64 (stoull), so that the
   whole range of j / q fits; the smaller types take the low bits. "" is 0. A value out of 64 bits
   throws std::out_of_range. */
inline uint64_t ClsValue::str_to_uint64(const std::string & str)
{
    if(str.empty()) { return 0; }
    if('-' == str[0]) { return static_cast<uint64_t>(std::stoll(str, nullptr, 10)); }
    return static_cast<uint64_t>(std::stoull(str, nullptr, 10));
}
inline uint64_t ClsValue::uint64(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<uint64_t>(data.uint64);
    case type_int64:    return static_cast<uint64_t>(data.int64);
    case type_uint32:   return static_cast<uint64_t>(data.uint32);
    case type_int32:    return static_cast<uint64_t>(data.int32);
    case type_uint16:   return static_cast<uint64_t>(data.uint16);
    case type_int16:    return static_cast<uint64_t>(data.int16);
    case type_uint8:    return static_cast<uint64_t>(data.uint8);
    case type_int8:     return static_cast<uint64_t>(data.int8);
    case type_char:     return static_cast<uint64_t>(data.ch);
    case type_double:   return static_cast<uint64_t>(data.v_double);
    case type_float:    return static_cast<uint64_t>(data.v_float);
    case type_str:      return static_cast<uint64_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline int64_t ClsValue::int64(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<int64_t>(data.uint64);
    case type_int64:    return static_cast<int64_t>(data.int64);
    case type_uint32:   return static_cast<int64_t>(data.uint32);
    case type_int32:    return static_cast<int64_t>(data.int32);
    case type_uint16:   return static_cast<int64_t>(data.uint16);
    case type_int16:    return static_cast<int64_t>(data.int16);
    case type_uint8:    return static_cast<int64_t>(data.uint8);
    case type_int8:     return static_cast<int64_t>(data.int8);
    case type_char:     return static_cast<int64_t>(data.ch);
    case type_double:   return static_cast<int64_t>(data.v_double);
    case type_float:    return static_cast<int64_t>(data.v_float);
    case type_str:      return static_cast<int64_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline uint32_t ClsValue::uint32(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<uint32_t>(data.uint64);
    case type_int64:    return static_cast<uint32_t>(data.int64);
    case type_uint32:   return static_cast<uint32_t>(data.uint32);
    case type_int32:    return static_cast<uint32_t>(data.int32);
    case type_uint16:   return static_cast<uint32_t>(data.uint16);
    case type_int16:    return static_cast<uint32_t>(data.int16);
    case type_uint8:    return static_cast<uint32_t>(data.uint8);
    case type_int8:     return static_cast<uint32_t>(data.int8);
    case type_char:     return static_cast<uint32_t>(data.ch);
    case type_double:   return static_cast<uint32_t>(data.v_double);
    case type_float:    return static_cast<uint32_t>(data.v_float);
    case type_str:      return static_cast<uint32_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline int32_t ClsValue::int32(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<int32_t>(data.uint64);
    case type_int64:    return static_cast<int32_t>(data.int64);
    case type_uint32:   return static_cast<int32_t>(data.uint32);
    case type_int32:    return static_cast<int32_t>(data.int32);
    case type_uint16:   return static_cast<int32_t>(data.uint16);
    case type_int16:    return static_cast<int32_t>(data.int16);
    case type_uint8:    return static_cast<int32_t>(data.uint8);
    case type_int8:     return static_cast<int32_t>(data.int8);
    case type_char:     return static_cast<int32_t>(data.ch);
    case type_double:   return static_cast<int32_t>(data.v_double);
    case type_float:    return static_cast<int32_t>(data.v_float);
    case type_str:      return static_cast<int32_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline uint16_t ClsValue::uint16(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<uint16_t>(data.uint64);
    case type_int64:    return static_cast<uint16_t>(data.int64);
    case type_uint32:   return static_cast<uint16_t>(data.uint32);
    case type_int32:    return static_cast<uint16_t>(data.int32);
    case type_uint16:   return static_cast<uint16_t>(data.uint16);
    case type_int16:    return static_cast<uint16_t>(data.int16);
    case type_uint8:    return static_cast<uint16_t>(data.uint8);
    case type_int8:     return static_cast<uint16_t>(data.int8);
    case type_char:     return static_cast<uint16_t>(data.ch);
    case type_double:   return static_cast<uint16_t>(data.v_double);
    case type_float:    return static_cast<uint16_t>(data.v_float);
    case type_str:      return static_cast<uint16_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline int16_t ClsValue::int16(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<int16_t>(data.uint64);
    case type_int64:    return static_cast<int16_t>(data.int64);
    case type_uint32:   return static_cast<int16_t>(data.uint32);
    case type_int32:    return static_cast<int16_t>(data.int32);
    case type_uint16:   return static_cast<int16_t>(data.uint16);
    case type_int16:    return static_cast<int16_t>(data.int16);
    case type_uint8:    return static_cast<int16_t>(data.uint8);
    case type_int8:     return static_cast<int16_t>(data.int8);
    case type_char:     return static_cast<int16_t>(data.ch);
    case type_double:   return static_cast<int16_t>(data.v_double);
    case type_float:    return static_cast<int16_t>(data.v_float);
    case type_str:      return static_cast<int16_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline uint8_t ClsValue::uint8(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<uint8_t>(data.uint64);
    case type_int64:    return static_cast<uint8_t>(data.int64);
    case type_uint32:   return static_cast<uint8_t>(data.uint32);
    case type_int32:    return static_cast<uint8_t>(data.int32);
    case type_uint16:   return static_cast<uint8_t>(data.uint16);
    case type_int16:    return static_cast<uint8_t>(data.int16);
    case type_uint8:    return static_cast<uint8_t>(data.uint8);
    case type_int8:     return static_cast<uint8_t>(data.int8);
    case type_char:     return static_cast<uint8_t>(data.ch);
    case type_double:   return static_cast<uint8_t>(data.v_double);
    case type_float:    return static_cast<uint8_t>(data.v_float);
    case type_str:      return static_cast<uint8_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline int8_t ClsValue::int8(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<int8_t>(data.uint64);
    case type_int64:    return static_cast<int8_t>(data.int64);
    case type_uint32:   return static_cast<int8_t>(data.uint32);
    case type_int32:    return static_cast<int8_t>(data.int32);
    case type_uint16:   return static_cast<int8_t>(data.uint16);
    case type_int16:    return static_cast<int8_t>(data.int16);
    case type_uint8:    return static_cast<int8_t>(data.uint8);
    case type_int8:     return static_cast<int8_t>(data.int8);
    case type_char:     return static_cast<int8_t>(data.ch);
    case type_double:   return static_cast<int8_t>(data.v_double);
    case type_float:    return static_cast<int8_t>(data.v_float);
    case type_str:      return static_cast<int8_t>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline char ClsValue::ch(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<char>(data.uint64);
    case type_int64:    return static_cast<char>(data.int64);
    case type_uint32:   return static_cast<char>(data.uint32);
    case type_int32:    return static_cast<char>(data.int32);
    case type_uint16:   return static_cast<char>(data.uint16);
    case type_int16:    return static_cast<char>(data.int16);
    case type_uint8:    return static_cast<char>(data.uint8);
    case type_int8:     return static_cast<char>(data.int8);
    case type_char:     return static_cast<char>(data.ch);
    case type_double:   return static_cast<char>(data.v_double);
    case type_float:    return static_cast<char>(data.v_float);
    case type_str:      return static_cast<char>(str_to_uint64(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline double ClsValue::v_double(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<double>(data.uint64);
    case type_int64:    return static_cast<double>(data.int64);
    case type_uint32:   return static_cast<double>(data.uint32);
    case type_int32:    return static_cast<double>(data.int32);
    case type_uint16:   return static_cast<double>(data.uint16);
    case type_int16:    return static_cast<double>(data.int16);
    case type_uint8:    return static_cast<double>(data.uint8);
    case type_int8:     return static_cast<double>(data.int8);
    case type_char:     return static_cast<double>(data.ch);
    case type_double:   return static_cast<double>(data.v_double);
    case type_float:    return static_cast<double>(data.v_float);
    case type_str:
        if(dstr == "nan")
        {
            vData data;
            data.uint64 = 0x7FFFFFFFFFFFFFFF;
            return data.v_double;
        }
        if(dstr.empty()) { return 0; }                     /* empty: 0 (a blank field) */
        return static_cast<double>(stod(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline float ClsValue::v_float(void) const
{
    switch(type)
    {
    case type_uint64:   return static_cast<float>(data.uint64);
    case type_int64:    return static_cast<float>(data.int64);
    case type_uint32:   return static_cast<float>(data.uint32);
    case type_int32:    return static_cast<float>(data.int32);
    case type_uint16:   return static_cast<float>(data.uint16);
    case type_int16:    return static_cast<float>(data.int16);
    case type_uint8:    return static_cast<float>(data.uint8);
    case type_int8:     return static_cast<float>(data.int8);
    case type_char:     return static_cast<float>(data.ch);
    case type_double:   return static_cast<float>(data.v_double);
    case type_float:    return static_cast<float>(data.v_float);
    case type_str:
        if(dstr == "nan")
        {
            vData data;
            data.uint32 = 0x7FFFFFFF;
            return data.v_float;
        }
        if(dstr.empty()) { return 0; }                     /* empty: 0 (a blank field) */
        return static_cast<float>(stof(dstr));
    case type_none:
    default:
        break;
    }
    return 0;
}
inline std::string ClsValue::str() const
{
    std::stringstream ss;
    std::string temp;
    switch(type)
    {
    case type_double:
        {   // effective 16 colmn
            char buff[512];
            size_t n;
            double a=1;
            if(data.v_double < 0) { a=-1; }
            for(n=0; n < 15; n++)
            {
                auto max = 10;
                for(size_t cnt=0; cnt<n; cnt++) max *= 10;
                if((a*data.v_double) < max) { break; }
            }
            char fmt[16];
            sprintf(fmt, "%%.%ldf", (16-n));
            sprintf(buff, fmt, data.v_double);
            temp = buff;
        } break;
    case type_float:
        {   // effective 7 colomn
            char buff[512];
            size_t n;
            float a=1;
            if(data.v_float < 0) { a=-1; }
            for(n=0; n < 6; n++)
            {
                auto max = 10;
                for(size_t cnt=0; cnt<n; cnt++) max *= 10;
                if((a*data.v_float) < max) { break; }
            }
            char fmt[16];
            sprintf(fmt, "%%.%ldf", (7-n));
            sprintf(buff, fmt, data.v_float);
            temp = buff;
        } break;
    case type_uint64:   ss << data.uint64;                   temp = ss.str();  break;
    case type_int64:    ss << data.int64;                    temp = ss.str();  break;
    case type_uint32:   ss << data.uint32;                   temp = ss.str();  break;
    case type_int32:    ss << data.int32;                    temp = ss.str();  break;
    case type_uint16:   ss << static_cast<int>(data.uint16); temp = ss.str();  break;
    case type_int16:    ss << static_cast<int>(data.int16);  temp = ss.str();  break;
    case type_uint8:    ss << static_cast<int>(data.uint8);  temp = ss.str();  break;
    case type_int8:     ss << static_cast<int>(data.int8);   temp = ss.str();  break;
    case type_char:     ss << static_cast<int>(data.int8);   temp = ss.str();  break;
    case type_str:      return dstr;
    case type_none:
    default:            return dstr;
    }
    return temp;
}
inline float ClsValue::value(void) const { return v_float(); }

#endif /* EMBKIT_CLSVALUE_HPP_ */
