/**
 * embkit (smon)
 *
 * @file    serial.cpp
 * @brief   Smon class (SerialMonitor)
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "embkit.hpp"
#if defined(_WIN32)
#include <windows.h>
#endif

/* ComList gives the names in the code page of the system on Windows (CP932: right for the
   console output of "ekit ports"); a Ruby string is UTF-8 */
static std::string comlist_utf8(const std::string & src)
{
#if defined(_WIN32)
    int wlen = MultiByteToWideChar(CP_ACP, 0, src.c_str(), static_cast<int>(src.size()), nullptr, 0);
    if(wlen <= 0) { return src; }
    std::wstring w(wlen, L'\0');
    MultiByteToWideChar(CP_ACP, 0, src.c_str(), static_cast<int>(src.size()), &w[0], wlen);
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), wlen, nullptr, 0, nullptr, nullptr);
    if(len <= 0) { return src; }
    std::string dst(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), wlen, &dst[0], len, nullptr, nullptr);
    return dst;
#else
    return src;
#endif
}

static mrb_value mrb_smon_comlist(mrb_state* mrb, mrb_value self);
static mrb_value mrb_smon_pipelist(mrb_state* mrb, mrb_value self);
static mrb_value mrb_smon_initialize(mrb_state * mrb, mrb_value self);
static mrb_value mrb_smon_send(mrb_state * mrb, mrb_value self);
static mrb_value mrb_smon_read_wait(mrb_state * mrb, mrb_value self);
static mrb_value mrb_smon_time(mrb_state * mrb, mrb_value self);
static mrb_value mrb_smon_close(mrb_state * mrb, mrb_value self);
static mrb_value mrb_smon_timer(mrb_state * mrb, mrb_value self);

mrb_value Application::smon_init(mrb_state * mrb, mrb_value self)
{
    std::lock_guard<std::mutex> lock(mtx_init);
    std::list<std::string> ports;
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    mrb_value item;
    for(auto idx=0; idx < argc; idx++)
    {
        switch(mrb_type(argv[idx]))
        {
        case MRB_TT_STRING:
            {
                std::string str(RSTRING_CSTR(mrb, argv[idx]));
                ports.push_back(str);
            }
            break;
        case MRB_TT_ARRAY:
            while( !mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])) )
            {
                if(MRB_TT_STRING == mrb_type(item))
                {
                    std::string str(RSTRING_CSTR(mrb, item));
                    ports.push_back(str);
                }
            }
            break;
        default:
            break;
        }
    }
    SerialMonitor * smon = new SerialMonitor(self, ports, timer);
    mrb_data_init(self, smon, &mrb_smon_context_type);
    push(smon);
    return self;
}

static mrb_value mrb_smon_comlist(mrb_state* mrb, mrb_value self)
{
    mrb_value arry = mrb_ary_new(mrb);
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    /* :all (serial ports, I2C buses, SPI devices), :i2c, :spi (#21); none: serial ports only.
       :open (#23): "*" in front of a port in use, " " for the others */
    bool serial = true, i2c = false, spi = false, sym = false, mark = false;
    for(auto idx=0; idx < argc; idx++)
    {
        if(MRB_TT_SYMBOL != mrb_type(argv[idx])) { continue; }
        std::string kind(mrb_sym_name(mrb, mrb_symbol(argv[idx])));
        if(kind == "open") { mark = true; continue; }
        if(!sym) { serial = false; sym = true; }
        if(kind == "all")      { serial = i2c = spi = true; }
        else if(kind == "i2c") { i2c = true; }
        else if(kind == "spi") { spi = true; }
        else { throw std::invalid_argument("Smon.comlist: :" + kind + ": not :all, :i2c, :spi or :open"); }
    }
    std::list<std::string> list;
    if(serial)
    {
        ComList comlist;
        for(auto & name : comlist.ref()) { list.push_back(comlist_utf8(name)); }
    }
    if(i2c) { list.splice(list.end(), i2c_port_list()); }
    if(spi) { list.splice(list.end(), spi_port_list()); }
    for(auto idx=0; idx < argc; idx++)
    {
        switch(mrb_type(argv[idx]))
        {
        case MRB_TT_STRING:
            {
                std::regex reg(RSTRING_CSTR(mrb, argv[idx]));
                std::list<std::string> temp(list);
                list.clear();
                for(auto & str : temp)
                {
                    if(std::regex_search(str, reg))
                    {
                        list.push_back(str);
                    }
                }
            }
            break;
        case MRB_TT_ARRAY:  /* Or List */
            {
                std::list<std::regex>  regs;
                mrb_value item;
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        std::string reg_str(RSTRING_CSTR(mrb, item));
                        regs.push_back(std::regex(reg_str, std::regex_constants::icase));
                    }
                }
                std::list<std::string> temp(list);
                list.clear();
                for(auto & str : temp)
                {
                    for(auto reg : regs)
                    {
                        if(std::regex_search(str, reg))
                        {
                            list.push_back(str);
                            break;
                        }
                    }
                }
            }
            break;
        default:
            break;
        }
    }
    if(mark) { list = mark_open_ports(list); }
    for(auto & str : list)
    {
        mrb_ary_push(mrb, arry , mrb_str_new_cstr(mrb, str.c_str()));
    }
    return arry ;
}
static mrb_value mrb_smon_pipelist(mrb_state* mrb, mrb_value self)
{
    mrb_value arry = mrb_ary_new(mrb);
    PipeList plist;
    std::list<std::string> list(plist.ref());
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    for(auto idx=0; idx < argc; idx++)
    {
        switch(mrb_type(argv[idx]))
        {
        case MRB_TT_STRING:
            {
                std::regex reg(RSTRING_CSTR(mrb, argv[idx]));
                std::list<std::string> temp(list);
                list.clear();
                for(auto & str : temp)
                {
                    if(std::regex_search(str, reg))
                    {
                        list.push_back(str);
                    }
                }
            }
            break;
        case MRB_TT_ARRAY:  /* Or List */
            {
                std::list<std::regex>  regs;
                mrb_value item;
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        std::string reg_str(RSTRING_CSTR(mrb, item));
                        regs.push_back(std::regex(reg_str, std::regex_constants::icase));
                    }
                }
                std::list<std::string> temp(list);
                list.clear();
                for(auto & str : temp)
                {
                    for(auto reg : regs)
                    {
                        if(std::regex_search(str, reg))
                        {
                            list.push_back(str);
                            break;
                        }
                    }
                }
            }
            break;
        default:
            break;
        }
    }
    for(auto & str : list)
    {
        mrb_ary_push(mrb, arry , mrb_str_new_cstr(mrb, str.c_str()));
    }
    return arry ;
}
mrb_value mrb_smon_initialize(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->smon_init(mrb, self);
        return result;
    }
    return mrb_nil_value();
}

mrb_value mrb_smon_send(mrb_state * mrb, mrb_value self)
{
    SerialMonitor * smon = static_cast<SerialMonitor *>(DATA_PTR(self));
    if(nullptr != smon)
    {
        BinaryControl * bin = nullptr;
        std::string data("");
        mrb_int idx = 0, timer = 0;
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if(MRB_TT_STRING == mrb_type(argv[0])) { data = RSTRING_CSTR(mrb, argv[0]); }
            else                                   { bin  = get_bedit_ptr(argv[0]);         }
            break;
        case 2:
            if(MRB_TT_INTEGER == mrb_type(argv[0]))
            {
                idx = mrb_integer(argv[0]);
                if(MRB_TT_STRING == mrb_type(argv[1])) { data = RSTRING_CSTR(mrb, argv[1]); }
                else                                   { bin  = get_bedit_ptr(argv[1]);         }
            }
            else if(MRB_TT_INTEGER == mrb_type(argv[1]))
            {
                if(MRB_TT_STRING == mrb_type(argv[0])) { data = RSTRING_CSTR(mrb, argv[0]); }
                else                                   { bin  = get_bedit_ptr(argv[0]);         }
                timer = mrb_integer(argv[1]);
            } else { }
            break;
        case 3:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))
               &&(MRB_TT_INTEGER == mrb_type(argv[2])))
            {
                idx   = mrb_integer(argv[0]);
                if(MRB_TT_STRING == mrb_type(argv[1])) { data = RSTRING_CSTR(mrb, argv[1]); }
                else                                   { bin  = get_bedit_ptr(argv[1]);         }
                timer = mrb_integer(argv[2]);
            }
            break;
        default:
            break;
        }
        if(nullptr != bin)
        {
            smon->send(idx, *bin, timer);
        }
        else if(0 < data.size())
        {
            BinaryControl bin(data);
            smon->send(idx, bin, timer);
        }
        else
        {
        }
    }
    return self;
}

mrb_value mrb_smon_read_wait(mrb_state * mrb, mrb_value self)
{
    SerialMonitor * smon = static_cast<SerialMonitor *>(DATA_PTR(self));
    if(nullptr != smon)
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if(1==argc)
        {
            BinaryControl * bin = get_bedit_ptr( argv[0] );
            if(nullptr != bin)
            {
                auto state = smon->read_wait(*bin);
                return mrb_fixnum_value(state);
            }
        }
    }
    return mrb_nil_value();
}

/* #32: smon.time: [the first byte on the line, the last data read] of the data given last by read_wait or Core.gets,
   seconds since 1970 as Time.now.to_f; nil: no data (a timer, a gap without data) */
mrb_value mrb_smon_time(mrb_state * mrb, mrb_value self)
{
    SerialMonitor * smon = static_cast<SerialMonitor *>(DATA_PTR(self));
    if((nullptr == smon) || (0 == smon->time_start())) { return mrb_nil_value(); }
    mrb_value times[] = { mrb_float_value(mrb, smon->time_start() / 1000000.0), mrb_float_value(mrb, smon->time_last() / 1000000.0) };
    return mrb_ary_new_from_values(mrb, 2, times);
}

mrb_value mrb_smon_close(mrb_state * mrb, mrb_value self)
{
    SerialMonitor * smon = static_cast<SerialMonitor *>(DATA_PTR(self));
    if(nullptr != smon)
    {
        smon->close();
        delete smon;
        DATA_PTR(self) = nullptr;
    }
    return self;
}

mrb_value mrb_smon_timer(mrb_state * mrb, mrb_value self)
{
    SerialMonitor * smon = static_cast<SerialMonitor *>(DATA_PTR(self));
    if(nullptr != smon)
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if(  (2==argc)
           &&(MRB_TT_INTEGER == mrb_type(argv[0]))
           &&(MRB_TT_INTEGER == mrb_type(argv[1])))
        {
            mrb_int mode  = mrb_integer(argv[0]);
            mrb_int timer = mrb_integer(argv[1]);
            smon->user_timer(mode, timer);
        }
    }
    return self;
}

SerialMonitor * get_smon_ptr(mrb_value & argv)
{
    if(!mrb_data_p(argv)) { return nullptr; }      /* not a Smon */
    const mrb_data_type * src_type = DATA_TYPE(argv);
    if( src_type == &mrb_smon_context_type )
    {
        SerialMonitor * smon = static_cast<SerialMonitor *>(DATA_PTR(argv));
        return smon;
    }
    return nullptr;
}

/* -------- << class SerialMonitor >>-------- */
SerialMonitor::SerialMonitor(mrb_value & self, std::list<std::string> & ports, std::vector<size_t> & timer_default)
  : com(ports.size()), oneshot(ports.size()), cache(ports.size()), sync(nullptr), cache_size(1024), rcv_enable(true),
    cpu(-1), rcv_start(0), rcv_last(0), restart(ports.size(), 0)
{
    for(size_t idx=0; idx < cache.size(); idx++)
    {
        cache[idx] = {idx, NONE, 0, nullptr };
    }
    SerialControl::Profile info = { 1200, SerialControl::odd, SerialControl::one, true, true };
    std::vector<std::regex> regs;
    std::vector<std::function<void(std::string&)>> act;
    regs.push_back(std::regex("one",  std::regex::icase));
    regs.push_back(std::regex("two",  std::regex::icase));
    regs.push_back(std::regex("none", std::regex::icase));
    regs.push_back(std::regex("even", std::regex::icase));
    regs.push_back(std::regex("odd",  std::regex::icase));
    /* #7: the times in ms, 0.1 ms steps (GAP=1.2) */
    regs.push_back(std::regex("GAP=[0-9]+(\\.[0-9]+)?", std::regex::icase));
    regs.push_back(std::regex("TO1=[0-9]+(\\.[0-9]+)?", std::regex::icase));
    regs.push_back(std::regex("TO2=[0-9]+(\\.[0-9]+)?", std::regex::icase));
    regs.push_back(std::regex("TO3=[0-9]+(\\.[0-9]+)?", std::regex::icase));
    regs.push_back(std::regex("rts(=(true|false))?", std::regex::icase));
    regs.push_back(std::regex("cpu=[0-9]+", std::regex::icase));
    regs.push_back(std::regex("lowlat(=(true|false))?", std::regex::icase));
    regs.push_back(std::regex("[0-9]+", std::regex::icase));
    act.push_back( [&](std::string & arg) { info.stop = SerialControl::one;    } );
    act.push_back( [&](std::string & arg) { info.stop = SerialControl::two;    } );
    act.push_back( [&](std::string & arg) { info.parity = SerialControl::none; } );
    act.push_back( [&](std::string & arg) { info.parity = SerialControl::even; } );
    act.push_back( [&](std::string & arg) { info.parity = SerialControl::odd;  } );
    for(size_t t_idx = 0; t_idx < 4; t_idx ++)
    {
        act.push_back( [&, t_idx](std::string & arg) { parse_ms(arg.substr(arg.find('=') + 1), timer[t_idx]); } );
    }
    act.push_back( [&](std::string & arg) { info.rtsctrl = (std::regex_match(arg, std::regex("rts=false", std::regex::icase)) ? false : true); } );
    act.push_back( [&](std::string & arg) { cpu = stoi(arg.substr(4)); } );
    act.push_back( [&](std::string & arg) { info.lowlat = !std::regex_match(arg, std::regex("lowlat=false", std::regex::icase)); } );
    act.push_back( [&](std::string & arg) { info.baud = stoi(arg); } );
    std::regex reg(",");
    std::unique_lock<std::mutex> lock(mtx);
    size_t idx = 0;
    try
    {
    for(auto & port : ports)
    {
        timer = timer_default;
        cpu   = -1;
        auto args = str_split( port, reg);
        auto name = *(args.begin());
        args.pop_front();
        if(device_port_name(name))
        {   /* i2c:BUS,ADDRESS[,r=N], spi:DEVICE[,HZ][,modeN][,r=N]: GAP= and TO1= .. TO3= as for a serial port */
            std::list<std::string> rest;
            for(auto arg : args)
            {
                bool is_timer = false;
                for(size_t r_idx = 5; r_idx <= 10; r_idx ++)     /* GAP= TO1= .. TO3=, cpu=N (not rts) */
                {
                    if(9 == r_idx) { continue; }
                    if(std::regex_match(arg, regs[r_idx])) { (act[r_idx])(arg); is_timer = true; break; }
                }
                if(!is_timer) { rest.push_back(arg); }
            }
            com[idx] = device_port_open(name, rest);
        }
        else
        {
        for(auto arg : args)
        {
            for(size_t idx=0, max=regs.size(); idx < max; idx++)
            {
                if(std::regex_match(arg, regs[idx]))
                {
                    (act[idx])(arg);
                    break;
                }
            }
        }
        com[idx] = SerialControl::createObject(name.c_str(), info);
        }
        cache[idx].buff  = static_cast<unsigned char *>(std::malloc(cache_size));
        cache[idx].cnt   = 0;
        cache[idx].state = WAKEUP;
        std::thread th(&SerialMonitor::reciver, this, idx);
        th.detach();
        auto lamda = [&]
        {
            if(cache[idx].state != WAKEUP)
            {
                return true;
            }
            return false;
        };
        cond.wait(lock, lamda);
        idx ++;
    }
    }
    catch(...)
    {
        /* a port did not open: close the ports opened before it and stop their receiver
           threads (they use this object), then let the caller see the exception */
        for(size_t i = 0; i < cache.size(); i ++)
        {
            if(nullptr == com[i]) { cache[i].state = CLOSE; }
        }
        lock.unlock();
        close();
        for(auto & item : cache)
        {
            std::free(item.buff);
            item.buff = nullptr;
        }
        throw;
    }
}
SerialMonitor::~SerialMonitor(void)
{
    this->close();
}
void SerialMonitor::close(void)
{
    bool is_open = false;
    std::unique_lock<std::mutex> lock(mtx);
    rcv_enable.store(false);
    try
    {
        for(auto idx=0; idx < com.size(); idx ++)
        {
            if(nullptr != com[idx])
            {
                com[idx]->close();
                is_open = true;
            }
        }
        if(is_open)
        {
            auto lamda = [this]
            {
                for(auto & cache : this->cache)
                {
                    if(cache.state != CLOSE)
                    {
                        return false;
                    }
                }
                return true;
            };
            cond.wait(lock, lamda);
            for(auto idx=0; idx < com.size(); idx ++)
            {
                delete com[idx];
                com[idx] = nullptr;
            }
            for(auto idx=0; idx < cache.size(); idx ++)
            {
                if(nullptr != cache[idx].buff)
                {
                    std::free(cache[idx].buff);
                    cache[idx].buff = nullptr;
                }
                cache[idx].cnt   = 0;
            }
            for(auto & item : rcv_cache)
            {
                std::free(item.buff);
                item.buff = nullptr;
            }
            rcv_cache.clear();
        }
    } catch(...) { }
}
void SerialMonitor::send(size_t idx, BinaryControl & bin, uint32_t timer)
{
    if( nullptr != com[idx])
    {
        if(0 < bin.size())
        {
            try
            {
//                std::lock_guard<std::mutex> lock(mtx);
                com[idx]->send(bin.ptr(), bin.size());
                std::this_thread::sleep_for(std::chrono::milliseconds(timer));
                if(nullptr != oneshot[idx])
                {
                    oneshot[idx]->restart();
                }
                else
                {   /* #7: the receiver waits with read_for(): the time outs again from now */
                    {
                        std::lock_guard<std::mutex> lock(mtx);
                        restart[idx] ++;
                    }
                    com[idx]->wake();
                }
            } catch(...) { }
        }
    }
}
static long long system_us(void)
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

/* #32: the time of the data in the cache, called with the lock after bytes were added (now: when they were read).
   A UART gives the bytes in pieces and late, never early: the first byte was on the line at least all the bytes
   so far before now. The earliest of these over the first bytes is used, so that one late piece does not
   matter; only the first 32 bytes, for a device with a baud rate that is a little different. */
void SerialMonitor::stamp(size_t idx, long long now)
{
    auto & item  = cache[idx];
    long long at = now - static_cast<long long>(item.cnt * com[idx]->byte_time());
    if((0 == item.start) || ((item.cnt <= 32) && (at < item.start))) { item.start = at; }
    item.last = now;
}

SerialMonitor::ReciveInfo SerialMonitor::read(BinaryControl & bin)
{
    ReciveInfo info = { 0, NONE, 0, nullptr };
    std::lock_guard<std::mutex> lock(mtx);
    if(0 < rcv_cache.size())
    {
        info = *(rcv_cache.begin());
        rcv_cache.pop_front();
        rcv_start = info.start;
        rcv_last  = info.last;
        if(0 < info.cnt)
        {
            auto data = bin.ptr();
            if(nullptr != data) { std::free(data); }
            bin.attach(info.buff, info.cnt);
        }
        else
        {
            std::free(info.buff);   /* an event without data has a buffer too (a timer: nullptr) */
            bin.resize(0);
        }
    }
    return info;
}
SerialMonitor::State SerialMonitor::read_wait(BinaryControl & bin)
{
    ReciveInfo rcv_info = { 0, NONE, 0, nullptr };
    auto lamda = [&]
    {
        for(size_t idx = 0; idx < cache.size(); idx ++)
        {
            if(cache[idx].state == CLOSE)
            {
                return true;
            }
        }
        if(0 < rcv_cache.size())
        {
            return true;
        }
        return false;
    };
    std::unique_lock<std::mutex> lock(mtx);
    cond.wait(lock, lamda);
    rcv_info = *(rcv_cache.begin());
    rcv_cache.pop_front();
    rcv_start = rcv_info.start;
    rcv_last  = rcv_info.last;
    if(0 < rcv_info.cnt)
    {
        auto data = bin.ptr();
        if(nullptr != data) { std::free(data); }
        bin.attach(rcv_info.buff, rcv_info.cnt);
    }
    else { std::free(rcv_info.buff); }  /* an event without data has a buffer too (a timer: nullptr) */
    return rcv_info.state;
}
void SerialMonitor::reciver(size_t idx)
{
    std::vector<size_t> timer;
    int cpu_no;
    {
        std::lock_guard<std::mutex> lock(mtx);
        timer  = this->timer;
        cpu_no = this->cpu;
    }
    if(!SerialControl::setHiPriorityThread(cpu_no) && (0 <= cpu_no))
    {   /* asked for (cpu=N): say that it is not as asked */
        fprintf(stderr, "cpu=%d: the receiver runs without SCHED_FIFO or not on CPU %d (rtprio in /etc/security/limits.conf, or root; see README)\n", cpu_no, cpu_no);
    }
    {
        std::lock_guard<std::mutex> lock(mtx);
        cache[idx].state = NONE;
        cond.notify_all();
    }
    auto user_timer = [&](size_t t_idx)
    {
        std::lock_guard<std::mutex> lock(mtx);
        if(CLOSE != cache[idx].state)
        {
            if( !com[idx]->rts_status() )
            {
                auto update_cache = [&](size_t idx)
                {
                    static const enum State evt_state[] = { GAP, TIME_OUT_1, TIME_OUT_2, TIME_OUT_3 };
                    cache[idx].state = evt_state[t_idx];
                    rcv_cache.push_back(cache[idx]);
                    cache[idx].cnt  = 0;
                    cache[idx].start = cache[idx].last = 0;
                    cache[idx].buff = static_cast<unsigned char *>(std::malloc(cache_size));
                };
                if(nullptr != sync)
                {
                    std::lock_guard<std::mutex> lock(sync->mtx);
                    update_cache(idx);
                    sync->cond.notify_all();
                }
                else
                {
                    update_cache(idx);
                }
                cond.notify_all();
            }
        }
    };
    /* #7: a port that can wait with a time out (Linux): one thread for the data and the time outs */
    if(com[idx]->has_read_for())
    {
        reciver_for(idx, timer, user_timer);
        return;
    }
    OneShotTimer timeout_evter(timer, user_timer);
    {
        std::lock_guard<std::mutex> lock(mtx);
        oneshot[idx] = &timeout_evter;
    }
    while((rcv_enable.load()) && (nullptr != com[idx]))
    {
        unsigned char data;
        size_t len;
        try
        {
            len = com[idx]->read(&(data), 1);
            if(0 == len) { break; }
            const long long now = system_us();
            if(rcv_enable.load())
            {
                timeout_evter.restart();
                std::lock_guard<std::mutex> lock(mtx);
                cache[idx].buff[cache[idx].cnt] = data;
                cache[idx].cnt += len;
                stamp(idx, now);
                if(cache_size <= cache[idx].cnt)
                {
                    if(nullptr != sync)
                    {
                        std::lock_guard<std::mutex> lock(sync->mtx);
                        cache[idx].state = CACHE_FULL;
                        rcv_cache.push_back(cache[idx]);
                        sync->cond.notify_all();
                    }
                    else
                    {
                        cache[idx].state = CACHE_FULL;
                        rcv_cache.push_back(cache[idx]);
                    }
                    cache[idx].buff  = static_cast<unsigned char *>(std::malloc(cache_size));
                    cache[idx].cnt   = 0;
                    cache[idx].start = cache[idx].last = 0;
                    cond.notify_all();
                }
            }
        } catch(...) { break; }
    }
    /* stop the time out thread before CLOSE: close() may delete this object as soon as every
       port is CLOSE, and the timer callback uses it */
    timeout_evter.stop();
    std::lock_guard<std::mutex> lock(mtx);
    oneshot[idx] = nullptr;
    rcv_enable.store(false);
    cache[idx].state = CLOSE;
    cache[idx].cnt   = 0;
    rcv_cache.push_back(cache[idx]);
    cache[idx].buff  = static_cast<unsigned char *>(std::malloc(cache_size));
    cache[idx].cnt   = 0;
    cond.notify_all();
}

/* #7: the receiver of a port with read_for() (Linux): it waits for the data and for the next time
   out together (ppoll, us), and reads all the bytes that are there. The time outs (GAP, TO1 .. TO3)
   count from the last data read (or from send()), on the steady clock. */
void SerialMonitor::reciver_for(size_t idx, const std::vector<size_t> & timer, std::function<void(size_t)> fire)
{
    using clock = std::chrono::steady_clock;
    auto last = clock::now();
    size_t next = 0;                /* the next time out: timer[next] after last */
    unsigned int seen;
    {
        std::lock_guard<std::mutex> lock(mtx);
        seen = restart[idx];
    }
    while(rcv_enable.load() && (nullptr != com[idx]))
    {
        long long wait = -1;
        if(next < timer.size())
        {
            auto due = last + std::chrono::microseconds(timer[next]);
            wait = std::chrono::duration_cast<std::chrono::microseconds>(due - clock::now()).count();
            if(wait < 0) { wait = 0; }
        }
        unsigned char buf[256];
        size_t len = 0;
        int result;
        try { result = com[idx]->read_for(buf, sizeof(buf), wait, len); } catch(...) { break; }
        if(result < 0) { break; }
        auto now = clock::now();
        const long long now_us = system_us();
        bool again = false;
        {
            std::lock_guard<std::mutex> lock(mtx);
            if(seen != restart[idx]) { seen = restart[idx]; again = true; }
        }
        if((1 == result) && rcv_enable.load())
        {
            std::lock_guard<std::mutex> lock(mtx);
            for(size_t pos = 0; pos < len; pos ++)
            {
                cache[idx].buff[cache[idx].cnt ++] = buf[pos];
                if(cache_size <= cache[idx].cnt)
                {
                    stamp(idx, now_us);
                    cache[idx].state = CACHE_FULL;
                    if(nullptr != sync)
                    {
                        std::lock_guard<std::mutex> lock(sync->mtx);
                        rcv_cache.push_back(cache[idx]);
                        sync->cond.notify_all();
                    }
                    else
                    {
                        rcv_cache.push_back(cache[idx]);
                    }
                    cache[idx].buff = static_cast<unsigned char *>(std::malloc(cache_size));
                    cache[idx].cnt  = 0;
                    cache[idx].start = cache[idx].last = 0;
                    cond.notify_all();
                }
            }
            if(0 < cache[idx].cnt) { stamp(idx, now_us); }
            last = now;
            next = 0;
            continue;
        }
        if(again)
        {
            last = now;
            next = 0;
            continue;
        }
        if((next < timer.size()) && (last + std::chrono::microseconds(timer[next]) <= now))
        {
            fire(next);
            next ++;
        }
    }
    std::lock_guard<std::mutex> lock(mtx);
    rcv_enable.store(false);
    cache[idx].state = CLOSE;
    cache[idx].cnt   = 0;
    rcv_cache.push_back(cache[idx]);
    cache[idx].buff  = static_cast<unsigned char *>(std::malloc(cache_size));
    cache[idx].cnt   = 0;
    cond.notify_all();
}

void SerialMonitor::user_timer(int mode, unsigned int tick)
{
    auto act_cyclic = [this]()
    {
        std::lock_guard<std::mutex> lock(mtx);
        ReciveInfo info = { 0, CTIMER, 0, nullptr };
        if(nullptr != sync)
        {
            std::lock_guard<std::mutex> lock(sync->mtx);
            rcv_cache.push_back(info);
            sync->cond.notify_all();
        }
        else
        {
            rcv_cache.push_back(info);
        }
        cond.notify_all();
    };
    auto act_oneshot = [this]()
    {
        std::lock_guard<std::mutex> lock(mtx);
        ReciveInfo info = { 0, UTIMER, 0, nullptr };
        if(nullptr != sync)
        {
            std::lock_guard<std::mutex> lock(sync->mtx);
            rcv_cache.push_back(info);
            sync->cond.notify_all();
        }
        else
        {
            rcv_cache.push_back(info);
        }
        cond.notify_all();
    };
    switch(mode)
    {
    case CTIMER:
        cyclic.start(tick, act_cyclic);
        break;
    case UTIMER:
        utimer.start(tick, act_oneshot);
        break;
    default:
        break;
    }
}

void embkit_init_smon(mrb_state * mrb)
{
    /* Class Smon */
    struct RClass * smon_class = mrb_define_class(mrb, "Smon", mrb->object_class);
    MRB_SET_INSTANCE_TT(smon_class, MRB_TT_CDATA);
    mrb_define_const(  mrb, smon_class, "GAP",              mrb_fixnum_value(SerialMonitor::GAP)                );
    mrb_define_const(  mrb, smon_class, "TO1",              mrb_fixnum_value(SerialMonitor::TIME_OUT_1)         );
    mrb_define_const(  mrb, smon_class, "TO2",              mrb_fixnum_value(SerialMonitor::TIME_OUT_2)         );
    mrb_define_const(  mrb, smon_class, "TO3",              mrb_fixnum_value(SerialMonitor::TIME_OUT_3)         );
    mrb_define_const(  mrb, smon_class, "CLOSE",            mrb_fixnum_value(SerialMonitor::CLOSE)              );
    mrb_define_const(  mrb, smon_class, "CACHE_FULL",       mrb_fixnum_value(SerialMonitor::CACHE_FULL)         );
    mrb_define_const(  mrb, smon_class, "CTIMER",           mrb_fixnum_value(SerialMonitor::CTIMER)             );
    mrb_define_const(  mrb, smon_class, "UTIMER",           mrb_fixnum_value(SerialMonitor::UTIMER)             );
    mrb_define_const(  mrb, smon_class, "NONE",             mrb_fixnum_value(SerialMonitor::NONE)               );
    mrb_define_module_function(mrb, smon_class, "comlist",  mrb_guard<mrb_smon_comlist>,       MRB_ARGS_ANY()              );
    mrb_define_module_function(mrb, smon_class, "pipelist", mrb_guard<mrb_smon_pipelist>,      MRB_ARGS_ANY()              );
    mrb_define_method( mrb, smon_class, "initialize",       mrb_guard<mrb_smon_initialize>,    MRB_ARGS_ANY()              );
    mrb_define_method( mrb, smon_class, "send",             mrb_guard<mrb_smon_send>,          MRB_ARGS_ANY()              );
    mrb_define_method( mrb, smon_class, "read_wait",        mrb_guard<mrb_smon_read_wait>,     MRB_ARGS_ANY()              );
    mrb_define_method( mrb, smon_class, "time",             mrb_guard<mrb_smon_time>,          MRB_ARGS_NONE()             );
    mrb_define_method( mrb, smon_class, "close",            mrb_guard<mrb_smon_close>,         MRB_ARGS_NONE()             );
    mrb_define_method( mrb, smon_class, "timer",            mrb_guard<mrb_smon_timer>,         MRB_ARGS_ANY()              );
}
