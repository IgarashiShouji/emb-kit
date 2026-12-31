#ifndef EMBKIT_HPP_
#define EMBKIT_HPP_

/**
 * embkit (smon)
 *
 * @file    embkit.hpp
 * @brief   classes and mruby interfaces shared by the sources
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "SerialControl.hpp"
#include "ComList.hpp"
#include "PipeList.hpp"
#include "lz4.h"
#include "qrcodegen.hpp"
#include "CmdOptions.hpp"
#include "ClsValue.hpp"

#include <sstream>
#include <string>
#include <list>
#include <vector>
#include <map>
#include <iostream>
#include <fstream>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <regex>
#include <filesystem>
#include <time.h>
#include <algorithm>
#include <system_error>

#include <sys/stat.h>

#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>

#include <mruby.h>
#include <mruby/array.h>
#include <mruby/class.h>
#include <mruby/compile.h>
#include <mruby/data.h>
#include <mruby/data.h>
#include <mruby/dump.h>
#include <mruby/error.h>
#include <mruby/hash.h>
#include <mruby/presym.h>
#include <mruby/proc.h>
#include <mruby/range.h>
#include <mruby/string.h>
#include <mruby/value.h>
#include <mruby/variable.h>

#include <OpenXLSX.hpp>


/**
 * a time in ms with up to one decimal (#7): "30", "1.2" -> us (0.1 ms steps; more decimals are
 * rounded to 0.1 ms). false if it is not a number.
 */
inline bool parse_ms(const std::string & text, size_t & us)
{
    static const std::regex reg("[0-9]+(\\.[0-9]+)?");
    if(!std::regex_match(text, reg)) { return false; }
    double ms = std::stod(text);
    if(1e9 < ms) { return false; }
    us = static_cast<size_t>(std::llround(ms * 10.0)) * 100;
    return true;
}

/* us -> "30", "1.2" (ms) */
inline std::string ms_text(size_t us)
{
    std::string text = std::to_string(us / 1000);
    if(0 != (us % 1000) / 100) { text += "." + std::to_string((us % 1000) / 100); }
    return text;
}

/**
 * One Shot Timer Control Class
 *
 * the times are in us (#7), on the steady clock (system_clock of Windows XP has steps of 15.6 ms)
 */
class OneShotTimer
{
private:
    uint32_t                                id;
    std::atomic<bool>                       running;
    std::atomic<unsigned int>               idx;
    std::vector<size_t>                     timer;
    std::function<void(size_t)>             act;
    std::atomic<std::chrono::steady_clock::time_point> begin;
    std::thread                             task;
    std::mutex                              mtx;        /*! mutex object                */
private:
    inline void start(void);
    inline unsigned long int get_timeout_tick(std::chrono::steady_clock::time_point now) const;
public:
    inline OneShotTimer(std::vector<size_t> & timer_list, std::function<void(size_t)> callback);
    inline ~OneShotTimer();
    inline void restart(void);
    inline void stop(void);
};
inline unsigned long int OneShotTimer::get_timeout_tick(std::chrono::steady_clock::time_point now) const
{
    if(idx.load() < timer.size())
    {
        auto interval = std::chrono::duration_cast<std::chrono::microseconds>(now - begin.load()).count();
        auto timeout_value = timer[idx.load()];
        if(interval < static_cast<long long>(timeout_value)) { return (timeout_value - interval); }
    }
    return 0;
}
inline void OneShotTimer::start(void)
{
    auto run = [this]()
    {
        while(running.load())
        {
            auto to_id = this->id;
            auto max = timer.size();
            if(idx.load() < max)
            {
                auto now = std::chrono::steady_clock::now();
                auto tick = this->get_timeout_tick(now);
                if(tick < timer[0])
                {
                    std::this_thread::sleep_for(std::chrono::microseconds(tick));
                    if(running.load())
                    {
                        std::lock_guard<std::mutex> lock(mtx);
                        uint32_t id = this->id;
                        auto idx = this->idx.load();
                        if((id == to_id)&&(idx < max))
                        {
                            act(idx);
                            this->idx.store(idx+1);
                        }
                    }
                }
                else
                {
                    if(200000 < timer[0]) { std::this_thread::sleep_for(std::chrono::microseconds(200000));   }
                    else                  { std::this_thread::sleep_for(std::chrono::microseconds(timer[0])); }
                }
            }
            else
            {
                if(200000 < timer[0]) { std::this_thread::sleep_for(std::chrono::microseconds(200000));   }
                else                  { std::this_thread::sleep_for(std::chrono::microseconds(timer[0])); }
            }
        }
        running.store(false);
    };
    /* set before the thread starts: a stop() right after start() must end it */
    running.store(true);
    task = std::thread(run);
}
inline void OneShotTimer::restart(void)
{
    std::lock_guard<std::mutex> lock(mtx);
    this->id ++;
    this->idx.store(timer.size());
    begin.store(std::chrono::steady_clock::now());
    if(!running.load())
    {
        if(task.joinable()) { task.join(); }
        this->idx.store(0);
        start();
    } else {
        this->idx.store(0);
    }
}
inline void OneShotTimer::stop(void)
{
    running.store(false);
    if(task.joinable()) { task.join(); }
}
inline OneShotTimer::OneShotTimer(std::vector<size_t> & timer_list, std::function<void(size_t)> callback)
  : id(0), running(true), idx(0), timer(timer_list), act(callback), begin(std::chrono::steady_clock::now())
{
    start();
}
inline OneShotTimer::~OneShotTimer(void)
{
    stop();
}

/**
 * Cyclic Timer Control Class
 *
 */
class CyclicTimer
{
private:
    std::atomic<bool>       running;
    std::thread             task;
    std::function<void()>   act;
    std::chrono::system_clock::time_point begin;
    unsigned int            count;
    unsigned int            interval;
public:
    inline CyclicTimer();
    inline ~CyclicTimer();
    inline unsigned long int get_timeout_tick(std::chrono::system_clock::time_point now) const;
    inline void start(unsigned int interval_ms, std::function<void()> callback);
    inline void stop();
};
inline CyclicTimer::CyclicTimer()
  : running(false)
{
}
inline CyclicTimer::~CyclicTimer()
{
    stop();
}
inline unsigned long int CyclicTimer::get_timeout_tick(std::chrono::system_clock::time_point now) const
{
    auto interval = std::chrono::duration_cast<std::chrono::milliseconds>(now - begin).count();
    auto timeout_value = count;
    if(interval < timeout_value) { return (timeout_value - interval); }
    return 0;
}
inline void CyclicTimer::start(unsigned int interval_ms, std::function<void()> callback)
{
    if(running.load()) { return; }
    running.store(true);
    begin    = std::chrono::system_clock::now();
    interval = interval_ms;
    count    = interval;
    act      = callback;
    auto run = [this]()
    {
        while(running.load())
        {
            auto now = std::chrono::system_clock::now();
            auto tick = this->get_timeout_tick(now);
            if(200 < tick) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); }
            else
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(tick));
                if(running.load())
                {
                    act();
                    if((0xffffffff-interval) < count) { begin = now; count = interval;  }
                    else                              {              count += interval; }
                }
            }
        }
    };
    task = std::thread(run);
}
inline void CyclicTimer::stop()
{
    running.store(false);
    if(task.joinable()) { task.join(); }
}

/* -- static const & functions -- */
/**
 * Base Object Class
 *
 */
class Object
{
protected:
    unsigned int id;
    std::map<unsigned int, Object *> * res;
public:
    inline Object(void);
    virtual ~Object(void);
    inline void setControlID(unsigned int id, std::map<unsigned int, Object *> * res);
    inline unsigned int ControlID(void);
};

/**
 * Binary Data Edit Class: the data of BinEdit (mruby) and of the sub commands conv, bin, csv and hex2bin
 *
 * get() and set() of a format (b c w s d i q j f v, upper case: big endian; aN AN hN HN) read and
 * write ClsValue; the mruby methods convert them to and from mruby values.
 */
class BinaryControl : public Object
{
protected:
    size_t length;
    size_t compress_size;
    size_t pos;
    unsigned char * data;

public:
    inline BinaryControl(void);
    inline BinaryControl(BinaryControl & src);
    inline BinaryControl(size_t size_);
    inline BinaryControl(size_t size_, unsigned char data);
    inline BinaryControl(const std::string & data);
    inline BinaryControl(std::list<BinaryControl *> & list_bin);
    virtual ~BinaryControl(void);
    inline unsigned char * ptr(void);
    inline size_t size(void) const;
    inline size_t get_pos(void) const;
    inline size_t ref_pos(void) const;
    inline void set_pos(size_t pos);
    void chg_compress(void);
    void alloc(size_t size);
    size_t resize(size_t size);
    void clone(mrb_int address, mrb_int size, const BinaryControl & src);
    inline void attach(unsigned char * ptr, size_t size);
    size_t loadBinaryFile(std::string & fname);
    void saveBinaryFile(std::string & fname);
    uint32_t compress(void);
    uint32_t uncompress(void);
    uint32_t memset(mrb_int address, mrb_int set_data, mrb_int sz);
    uint32_t memcpy(mrb_int address_dst, mrb_int address_src, BinaryControl & src, mrb_int len);
    int32_t memcmp(mrb_int address_dst, mrb_int address_src, BinaryControl & src, mrb_int len);
    uint32_t write(mrb_int address, std::string & data, mrb_int size);
    uint32_t write_big(mrb_int address, std::string & src, mrb_int size);
    uint32_t dump(mrb_int address, mrb_int size, std::string & output) const;
    uint32_t dump_big(mrb_int address, mrb_int size, std::string & output) const;
    struct FormatItem { char ch; long long len; };     /* len: of aN AN hN HN (-1: none) */
    static std::vector<FormatItem> format_items(const std::string & format);
    void swap(BinaryControl & src);
    void cat(const BinaryControl & src);
    size_t get(std::list<ClsValue> & values, const std::string & format, size_t address) const;
    size_t set(size_t address, const std::string & format, const std::list<ClsValue> & values);
    bool get(mrb_state * mrb, uint32_t address, std::string & format_, mrb_value & array);
    mrb_int set(mrb_state * mrb, uint32_t address, std::string & format_, mrb_value & array);
    unsigned short modbus_crc16(void);
    unsigned char crc8(void);
    uint32_t crc32(void);
    unsigned char sum(void);
    unsigned char xsum(void);
};

/**
 * Regexp methods on c++ for mruby
 *
 */
class CppRegexp: public Object
{
private:
    std::vector<std::regex> regs;
public:
    inline CppRegexp(void);
    inline CppRegexp(std::string & str);
    inline CppRegexp(const char * str_);
    inline CppRegexp(const std::list<std::string> & arg);
    virtual ~CppRegexp(void);
    inline void reg_add(const std::string & str);
    inline void reg_add(const std::list<std::string> & arg);
    inline unsigned int length(void);
    bool match(const std::string & str);
    std::list<std::string> match(std::list<std::string> & text);
    std::list<std::string> grep(std::list<std::string> & text);
    void replace(std::list<std::string> & text, const char * rep);
    unsigned int select(const char * str);
    inline unsigned int select(const std::string & str) { return select(str.c_str()); }
    std::string replace(size_t idx, const std::string & str, const char * rep);
    std::list<std::string> split(std::string & src);
};

/**
 * Worker Thread Control for mruby
 *
 */
class WorkerThread : public Object
{
public:
    enum Status { Stop, Wakeup, Run, Wait, WaitStop };
protected:
    enum Status             state;
    mrb_state *             mrb;
    size_t                  loop_cnt;
    mrb_value               proc;
    std::thread             th_ctrl;
    std::mutex              mtx;
    std::condition_variable cond;
protected:
    struct FifoItem
    {
        std::string                 str;
        unsigned char *             data;
        size_t                      len;
    };
    std::list<FifoItem>             fifo;
    std::mutex                      mtx_fifo;
    std::condition_variable         cond_fifo;
public:
    inline WorkerThread(void);
    virtual ~WorkerThread(void);
    bool start(mrb_state * mrb, mrb_value self);
    void run_context(size_t id);
    void join(void);
    inline enum Status get_state(void) const;
    void wait(mrb_state * mrb);
    inline void notify(void);
    inline mrb_value notify(mrb_state * mrb, mrb_value & proc);
    inline mrb_value sync(mrb_state * mrb, mrb_value & proc);
    void stop(mrb_state * mrb);

    mrb_value fifo_push(mrb_state * mrb, mrb_value self);
    mrb_value fifo_pop(mrb_state * mrb, mrb_value self);
    mrb_value fifo_len(mrb_state * mrb, mrb_value self);
    mrb_value fifo_wait(mrb_state * mrb, mrb_value self);
};

/**
 * Serial communication Control class for mruby
 *
 */
class SerialMonitor : public Object
{
public:
    enum State { GAP = 0, TIME_OUT_1, TIME_OUT_2, TIME_OUT_3, CACHE_FULL, CLOSE, CTIMER, UTIMER, WAKEUP, NONE };
    struct ReciveInfo
    {
        size_t          idx;
        enum State      state;
        unsigned int    cnt;
        unsigned char * buff;
        long long       start;      /* #32: the first byte on the line, the last data read: [us] since 1970, 0: none */
        long long       last;
    };
    struct Sync
    {
        std::mutex              mtx;
        std::condition_variable cond;
    };
protected:
    std::vector<SerialControl *>    com;
    std::vector<OneShotTimer *>     oneshot;
    std::vector<ReciveInfo>         cache;
    struct Sync *                   sync;
    unsigned int                    cache_size;
    std::atomic<bool>               rcv_enable;
    CyclicTimer                     cyclic;
    CyclicTimer                     utimer;
    std::mutex                      mtx;
    std::condition_variable         cond;
    std::list<ReciveInfo>           rcv_cache;
    std::vector<size_t>             timer;          /* GAP, TO1 .. TO3 [us] of the port being opened */
    int                             cpu;            /* cpu=N of the port being opened (-1: none) */
    long long                       rcv_start;      /* #32: start and last of the data given last by read(), read_wait() */
    long long                       rcv_last;
    std::vector<unsigned int>       restart;        /* send(): the time outs again from now (read_for ports) */
public:
    SerialMonitor(mrb_value & self, std::list<std::string> & ports, std::vector<size_t> & timer_def);
    virtual ~SerialMonitor(void);
    void close(void);
    void send(size_t idx, BinaryControl & bin, uint32_t timer);
    SerialMonitor::ReciveInfo read(BinaryControl & bin);
    SerialMonitor::State read_wait(BinaryControl & bin);
    void stamp(size_t idx, long long now);
    inline long long time_start(void) const { return rcv_start; }
    inline long long time_last(void) const { return rcv_last; }
    void reciver(size_t id);
    void reciver_for(size_t idx, const std::vector<size_t> & timer, std::function<void(size_t)> fire);
    void user_timer(int mode, unsigned int tick);
    inline void set_sync(SerialMonitor::Sync * sync);
    inline SerialMonitor::ReciveInfo refInfo(void);
};

/**
 * Spread sheet edit Control class for mruby
 *
 */
class OpenXLSXCtrl : public Object
{
public:
    enum Type { Empty, Boolean, Integer, Float, Error, String };
    union Data { int vint; float vfloat; std::string * str; };
protected:
    OpenXLSX::XLDocument  doc;
    OpenXLSX::XLWorkbook  book;
    OpenXLSX::XLWorksheet sheet;

public:
    inline OpenXLSXCtrl(void);
    virtual ~OpenXLSXCtrl(void);
//  void create(const std::string & fname)           { doc.create(fname, true);     }
    inline void create(const std::string & fname);
    inline void open(const std::string & fname);
    inline void workbook(void);
    inline std::vector<std::string> getWorkSheetNames(void);
    void worksheet(std::string & sheet_name);
    inline void set_sheet_name(std::string & sheet_name);
    inline void set_cell_value(std::string & cell, int val);
    inline void set_cell_value(std::string & cell, char * val);
    inline void set_cell_value(std::string & cell, float val);
    OpenXLSXCtrl::Type get_cell(std::string & cell, OpenXLSXCtrl::Data & val) const;
    inline void save(void);
    inline void close(void);
};

/* -- inline methods -- */
inline unsigned char toValue(unsigned char data)
{
    unsigned char val=0xff;
         if(('0' <= data) && (data<='9')) { val = data - '0';      }
    else if(('a' <= data) && (data<='f')) { val = 10 + data - 'a'; }
    else if(('A' <= data) && (data<='F')) { val = 10 + data - 'A'; }
    else                                  { }
    return val;
}

inline auto str_split = [](std::string & src, std::regex & reg)
{
    std::list<std::string> result;
    std::copy( std::sregex_token_iterator{src.begin(), src.end(), reg, -1}, std::sregex_token_iterator{}, std::back_inserter(result) );
    return result;
};

inline Object::Object(void)
  : id(0), res(nullptr)
{
}

inline Object::~Object(void)
{
    if(nullptr != res)
    {
        res->erase(id);
    }
}

inline void Object::setControlID(unsigned int id, std::map<unsigned int, Object *> * res)
{
    if(nullptr != res)
    {
        this->id = id;
        this->res = res;
        (*res)[id] = this;
    }
}

inline unsigned int Object::ControlID(void)
{
    return this->id;
}

inline BinaryControl::BinaryControl(void)
  : length(0), compress_size(0), pos(0), data(nullptr)
{
}

inline BinaryControl::BinaryControl(BinaryControl & src)
  : length(0), compress_size(0), pos(0), data(nullptr)
{
    clone(0, src.length, src);
}

inline BinaryControl::BinaryControl(size_t size_)
  : length(0), compress_size(0), pos(0), data(nullptr)
{
    alloc(size_);
}

inline BinaryControl::BinaryControl(size_t size_, unsigned char data)
  : length(0), compress_size(0), pos(0), data(nullptr)
{
    alloc(size_);
    std::memset(this->data, data, size_);
}

inline BinaryControl::BinaryControl(const std::string & data_)
  : length(0), compress_size(0), pos(0), data(nullptr)
{
    std::string data(data_);
    auto reg_file = std::regex("^file:");
    auto reg_comp = std::regex("^compress:");
    auto reg_text = std::regex("^tx:");
    if(std::regex_search(data, reg_file))
    {   /* file */
        auto fname= std::regex_replace(data, reg_file, "");
        loadBinaryFile(fname);
    }
    else if(std::regex_search(data, reg_comp))
    {   /* compress file */
        auto fname= std::regex_replace(data, reg_comp, "");
        loadBinaryFile(fname);
        chg_compress();
    }
    else if(std::regex_search(data, reg_text))
    {   /* text data */
        data = std::regex_replace(data, reg_text, "");
        alloc(data.size());
        std::memcpy( this->data, data.c_str(), length);
    }
    else
    {
        data = std::regex_replace(data, std::regex("[^0-9a-fA-F]"), "");
        alloc(data.size()/2);
        length = this->write(0, data, static_cast<mrb_int>(length));
    }
}

inline BinaryControl::BinaryControl(std::list<BinaryControl *> & list_bin)
  : length(0), compress_size(0), pos(0), data(nullptr)
{
    for(auto & bin : list_bin)
    {
        length += bin->size();
    }
    alloc(length);
    size_t addr = 0;
    for(auto & bin : list_bin)
    {
        std::memcpy(&(data[addr]), &(bin->data[0]), bin->length);
        addr += bin->length;
    }
}

inline unsigned char * BinaryControl::ptr(void)
{
    return data;
}

inline size_t BinaryControl::size(void) const
{
    if(0 < compress_size)
    {
        return compress_size;
    }
    return length;
}

inline size_t BinaryControl::get_pos(void) const
{
    if(pos < size())
    {
        return pos;
    }
    return 0;
}

inline size_t BinaryControl::ref_pos(void) const
{
    return pos;
}

inline void BinaryControl::set_pos(size_t pos)
{
    this->pos = pos;
}

inline void BinaryControl::attach(unsigned char * ptr, size_t size)
{
    compress_size = pos = 0;
    length = size;
    data = ptr;
}

inline CppRegexp::CppRegexp(void)
  : regs(0)
{
}

inline CppRegexp::CppRegexp(std::string & str)
  : regs(1)
{
    std::regex reg(str);
    regs[0] = reg;
}

inline CppRegexp::CppRegexp(const char * arg)
  : regs(1)
{
    std::string str(arg);
    std::regex reg(str);
    regs[0] = reg;
}

inline CppRegexp::CppRegexp(const std::list<std::string> & arg)
  : regs(arg.size())
{
    unsigned int idx = 0;
    for(auto & str : arg)
    {
        std::regex reg(str);
        regs[idx] = reg;
        idx ++;
    }
}

inline void CppRegexp::reg_add(const std::string & str)
{

    std::regex reg(str);
    regs.push_back(reg);
}

inline void CppRegexp::reg_add(const std::list<std::string> & arg)
{
    for(auto & str : arg)
    {
        reg_add(str);
    }
}

inline unsigned int CppRegexp::length(void)
{
    return regs.size();
}

inline WorkerThread::WorkerThread(void)
  : state(Stop), mrb(nullptr), loop_cnt(0)
{
}

inline enum WorkerThread::Status WorkerThread::get_state(void) const
{
    return state;
}

inline void WorkerThread::notify(void)
{
    std::lock_guard<std::mutex> lock(mtx);
    state = Run;
    cond.notify_all();
}

inline mrb_value WorkerThread::notify(mrb_state * mrb, mrb_value & proc)
{
    std::lock_guard<std::mutex> lock(mtx);
    auto result = mrb_yield_argv(mrb, proc, 0, NULL);
    state = Run;
    cond.notify_all();
    return result;
}

inline mrb_value WorkerThread::sync(mrb_state * mrb, mrb_value & proc)
{
    std::lock_guard<std::mutex> lock(mtx);
    auto result = mrb_yield_argv(mrb, proc, 0, NULL);
    return result;
}

inline void SerialMonitor::set_sync(SerialMonitor::Sync * sync)
{
    std::lock_guard<std::mutex> lock(mtx);
    this->sync = sync;
}

inline SerialMonitor::ReciveInfo SerialMonitor::refInfo(void)
{
    if(0 < rcv_cache.size())
    {
        return *(rcv_cache.begin());
    }
    ReciveInfo info = { 0, NONE, 0, nullptr };
    return info;
}

inline OpenXLSXCtrl::OpenXLSXCtrl(void)
{
}

inline void OpenXLSXCtrl::create(const std::string & fname)
{
    doc.create(fname, OpenXLSX::XLForceOverwrite);  /* same as the old create(fname) */
}

inline void OpenXLSXCtrl::open(const std::string & fname)
{
    doc.open(fname);
}

inline void OpenXLSXCtrl::workbook(void)
{
    book = doc.workbook();
}

inline std::vector<std::string> OpenXLSXCtrl::getWorkSheetNames(void)
{
    return book.worksheetNames();
}

inline void OpenXLSXCtrl::set_sheet_name(std::string & sheet_name)
{
    sheet.setName(sheet_name);
}

inline void OpenXLSXCtrl::set_cell_value(std::string & cell, int val)
{
    sheet.cell(OpenXLSX::XLCellReference(cell)).value() = val;
}

inline void OpenXLSXCtrl::set_cell_value(std::string & cell, char * val)
{
    sheet.cell(OpenXLSX::XLCellReference(cell)).value() = val;
}

inline void OpenXLSXCtrl::set_cell_value(std::string & cell, float val)
{
    uint32_t bits;
    memcpy(&bits, &val, sizeof(bits));   /* the bits of the float (was union DWord of MyUtilities) */
    if((bits & 0x7fffff) != 0x7fffff)
    {
        sheet.cell(OpenXLSX::XLCellReference(cell)).value() = val;
    }
    else
    {
        sheet.cell(OpenXLSX::XLCellReference(cell)).value() = "NaN";
    }
}

inline void OpenXLSXCtrl::save(void)
{
    doc.save();
}

inline void OpenXLSXCtrl::close(void)
{
    doc.close();
}



/* -- mruby data types (main.cpp) -- */
extern const struct mrb_data_type mrb_core_context_type;
extern const struct mrb_data_type mrb_bedit_context_type;
extern const struct mrb_data_type mrb_cpp_regexp_context_type;
extern const struct mrb_data_type mrb_thread_context_type;
extern const struct mrb_data_type mrb_smon_context_type;
extern const struct mrb_data_type mrb_xlsx_context_type;

/* -- C++ objects of a Ruby value (nullptr if the value is not one) -- */
BinaryControl * get_bedit_ptr(mrb_value & argv);
void embkit_init_bedit_hex(mrb_state * mrb, struct RClass * bedit_class);  /* hexfile.cpp */
/* device-port.cpp: i2c:... and spi:... ports of SerialMonitor */
bool device_port_name(const std::string & name);
SerialControl * device_port_open(const std::string & name, const std::list<std::string> & args);
SerialMonitor * get_smon_ptr(mrb_value & argv);

/* -- program main (main.cpp) and the ekit sub commands (ekit.cpp) -- */
CmdOptions smon_options(const std::string & caption);
void print_version(const std::string & name);
void print_help_misc(void);
const char * software_revision(void);
int run_application(const std::string & program, const CmdOptions & opts);
std::string invoked_name(const char * argv0);
std::string makeQRsvg(const std::string & arg);
int ekit_main(int argc, char * argv[]);

/* -- mruby classes: registered by main.cpp -- */
void embkit_init_bedit(mrb_state * mrb);   /* binedit.cpp: BinEdit */
void embkit_init_regexp(mrb_state * mrb);  /* regexp.cpp: CppRegexp */
void embkit_init_thread(mrb_state * mrb);  /* thread.cpp: WorkerThread */
void embkit_init_smon(mrb_state * mrb);    /* serial.cpp: Smon */
void embkit_init_xlsx(mrb_state * mrb);    /* xlsx.cpp: OpenXLSX */
void embkit_init_device(mrb_state * mrb);  /* device.cpp: Gpio, I2c, Spi */

/**
 * Every method is registered through this wrapper: a C++ exception (a serial port that does not
 * open, a file error, ...) becomes a Ruby RuntimeError with the same message, so that a script
 * can rescue it. Before, it went through the mruby VM up to main() and ended the program.
 * The C++ frames are unwound before mrb_raise() (longjmp) is called.
 */
template<mrb_func_t func>
inline mrb_value mrb_guard(mrb_state * mrb, mrb_value self)
{
    char msg[512];
    try
    {
        return func(mrb, self);
    }
    catch(const std::exception & exp) { std::snprintf(msg, sizeof(msg), "%s", exp.what()); }
    catch(...)                        { std::snprintf(msg, sizeof(msg), "unknown C++ exception"); }
    mrb_raise(mrb, E_RUNTIME_ERROR, msg);
    return mrb_nil_value();     /* not reached */
}


/* -- Application -- */
/**
 * Smon Program main Class
 *
 */
class Application : public Object
{
protected:
    mrb_state *                             mrb_main;
    std::string                             prog;
    static Application *                    obj;
    const CmdOptions &                      opts;
    std::vector<std::string> &              args;
    std::vector<size_t>                     timer;
    unsigned int                            id;
    std::atomic<bool>                       is_gets;
    std::atomic<bool>                       is_cin_open;
    std::list<std::string>                  list_cin;
    std::thread                             cin_th;
    SerialMonitor::Sync                     cin_cync;
    std::map<unsigned int, Object *>        res;
    std::mutex                              mtx_init;
    Core *                                  core;

private:
    void push(Object * obj)
    {
        if(nullptr != obj)
        {
            for(unsigned int id = this->id + 1; id != this->id; id ++)
            {
                if(res.count(id) == 0)
                {
                    this->id = id;
                    obj->setControlID(id, &res);
                    break;
                }
            }
        }
    }
    void exit(int code) { }
    inline void garbage_collect(mrb_state * mrb)
    {
        if((nullptr != mrb_main) && (mrb == mrb_main))
        {
#if 0
            mrb_garbage_collect(mrb_main);
#endif
        }
    }

public:
    static Application * getObject(mrb_state * mrb);
    Application(std::string & program, const CmdOptions & optmap, std::vector<std::string> & arg)
      : mrb_main(nullptr), prog(program), opts(optmap), args(arg), timer(4), id(1), core(nullptr)
    {
        obj = this;
        timer[0] =   30000;     /* [us] (#7) */
        timer[1] =  300000;
        timer[2] =  500000;
        timer[3] = 1000000;
        is_gets.store(false);
        is_cin_open.store(true);
        core = Core::createObject();
    }
    virtual ~Application(void)
    {
        if( is_gets.load() ) { is_cin_open.store(false); }
        if(nullptr != core)  { delete core; core = nullptr; }
        std::lock_guard<std::mutex> lock(mtx_init);
        /* ~Object() erases itself from res: take each one out before delete */
        while(!res.empty())
        {
            auto it = res.begin();
            Object * item = it->second;
            res.erase(it);
            delete item;
        }
    }

    mrb_value core_get_args(mrb_state * mrb, mrb_value self);
    mrb_value core_get_opts(mrb_state * mrb, mrb_value self);
    mrb_value core_prog(mrb_state * mrb, mrb_value self);
    mrb_value core_gets(mrb_state * mrb, mrb_value self);
    mrb_value core_rawkey(mrb_state * mrb, mrb_value self);
    mrb_value core_term_size(mrb_state * mrb, mrb_value self);
    /* Source/<class>.cpp */
    mrb_value bedit_init(mrb_state * mrb, mrb_value self);
    mrb_value cppregexp_init(mrb_state * mrb, mrb_value self);
    mrb_value thread_init(mrb_state * mrb, mrb_value self);
    mrb_value smon_init(mrb_state * mrb, mrb_value self);
    mrb_value xlsx_init(mrb_state * mrb, mrb_value self);
    static bool script_result(mrb_state * mrb, mrbc_context * ctx, int & status);
    int main(void);
};

#endif /* EMBKIT_HPP_ */
