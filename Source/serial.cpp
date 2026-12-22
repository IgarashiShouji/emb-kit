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
  : com(ports.size()), oneshot(ports.size()), cache(ports.size()), sync(nullptr), cache_size(1024), rcv_enable(true)
{
    for(size_t idx=0; idx < cache.size(); idx++)
    {
        cache[idx] = {idx, NONE, 0, nullptr };
    }
    SerialControl::Profile info = { 1200, SerialControl::odd, SerialControl::one, true };
    std::vector<std::regex> regs;
    std::vector<std::function<void(std::string&)>> act;
    regs.push_back(std::regex("one",  std::regex::icase));
    regs.push_back(std::regex("two",  std::regex::icase));
    regs.push_back(std::regex("none", std::regex::icase));
    regs.push_back(std::regex("even", std::regex::icase));
    regs.push_back(std::regex("odd",  std::regex::icase));
    regs.push_back(std::regex("GAP=[0-9]+", std::regex::icase));
    regs.push_back(std::regex("TO1=[0-9]+", std::regex::icase));
    regs.push_back(std::regex("TO2=[0-9]+", std::regex::icase));
    regs.push_back(std::regex("TO3=[0-9]+", std::regex::icase));
    regs.push_back(std::regex("rts(=(true|false))?", std::regex::icase));
    regs.push_back(std::regex("[0-9]+", std::regex::icase));
    act.push_back( [&](std::string & arg) { info.stop = SerialControl::one;    } );
    act.push_back( [&](std::string & arg) { info.stop = SerialControl::two;    } );
    act.push_back( [&](std::string & arg) { info.parity = SerialControl::none; } );
    act.push_back( [&](std::string & arg) { info.parity = SerialControl::even; } );
    act.push_back( [&](std::string & arg) { info.parity = SerialControl::odd;  } );
    act.push_back( [&](std::string & arg) { timer[0] = stoi(std::regex_replace(arg, std::regex("GAP=([0-9]+)", std::regex::icase), "$1")); } );
    act.push_back( [&](std::string & arg) { timer[1] = stoi(std::regex_replace(arg, std::regex("TO1=([0-9]+)", std::regex::icase), "$1")); } );
    act.push_back( [&](std::string & arg) { timer[2] = stoi(std::regex_replace(arg, std::regex("TO2=([0-9]+)", std::regex::icase), "$1")); } );
    act.push_back( [&](std::string & arg) { timer[3] = stoi(std::regex_replace(arg, std::regex("TO3=([0-9]+)", std::regex::icase), "$1")); } );
    act.push_back( [&](std::string & arg) { info.rtsctrl = (std::regex_match(arg, std::regex("rts=false", std::regex::icase)) ? false : true); } );
    act.push_back( [&](std::string & arg) { info.baud = stoi(arg); } );
    std::regex reg(",");
    std::unique_lock<std::mutex> lock(mtx);
    size_t idx = 0;
    try
    {
    for(auto & port : ports)
    {
        timer = timer_default;
        auto args = str_split( port, reg);
        auto name = *(args.begin());
        args.pop_front();
        if(device_port_name(name))
        {   /* i2c:BUS,ADDRESS[,r=N], spi:DEVICE[,HZ][,modeN][,r=N]: GAP= and TO1= .. TO3= as for a serial port */
            std::list<std::string> rest;
            for(auto arg : args)
            {
                bool is_timer = false;
                for(size_t r_idx = 5; r_idx <= 8; r_idx ++)
                {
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
            } catch(...) { }
        }
    }
}
SerialMonitor::ReciveInfo SerialMonitor::read(BinaryControl & bin)
{
    ReciveInfo info = { 0, NONE, 0, nullptr };
    std::lock_guard<std::mutex> lock(mtx);
    if(0 < rcv_cache.size())
    {
        info = *(rcv_cache.begin());
        rcv_cache.pop_front();
        if(0 < info.cnt)
        {
            auto data = bin.ptr();
            if(nullptr != data) { std::free(data); }
            bin.attach(info.buff, info.cnt);
        }
        else
        {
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
    if(0 < rcv_info.cnt)
    {
        auto data = bin.ptr();
        if(nullptr != data) { std::free(data); }
        bin.attach(rcv_info.buff, rcv_info.cnt);
    }
    return rcv_info.state;
}
void SerialMonitor::reciver(size_t idx)
{
    SerialControl::setHiPriorityThread();
    std::vector<size_t> timer;
    {
        std::lock_guard<std::mutex> lock(mtx);
        timer = this->timer;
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
            if(rcv_enable.load())
            {
                timeout_evter.restart();
                std::lock_guard<std::mutex> lock(mtx);
                cache[idx].buff[cache[idx].cnt] = data;
                cache[idx].cnt += len;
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
    mrb_define_method( mrb, smon_class, "close",            mrb_guard<mrb_smon_close>,         MRB_ARGS_NONE()             );
    mrb_define_method( mrb, smon_class, "timer",            mrb_guard<mrb_smon_timer>,         MRB_ARGS_ANY()              );
}
