/**
 * embkit (smon)
 *
 * @file    main.cpp
 * @brief   application, Core class and the program main
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "embkit.hpp"
#include "gitdiff.hpp"
#include "pack.hpp"
#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

/* -- prototypes for mruby interfaces -- */
static mrb_value mrb_core_tick(mrb_state* mrb, mrb_value self);
static mrb_value mrb_core_date(mrb_state* mrb, mrb_value self);
static mrb_value mrb_core_gets(mrb_state* mrb, mrb_value self);
static mrb_value mrb_core_exists(mrb_state* mrb, mrb_value self);
static mrb_value mrb_core_file_timestamp(mrb_state* mrb, mrb_value self);
static mrb_value mrb_core_make_qr(mrb_state* mrb, mrb_value self);
static mrb_value mrb_core_get_args(mrb_state * mrb, mrb_value self);
static mrb_value mrb_core_get_opts(mrb_state * mrb, mrb_value self);
static mrb_value mrb_core_prog(mrb_state * mrb, mrb_value self);
static mrb_value mrb_core_rawkey(mrb_state * mrb, mrb_value self);
static mrb_value mrb_core_term_size(mrb_state * mrb, mrb_value self);
static void mrb_core_context_free(mrb_state * mrb, void * ptr);

/* -- static tables -- */
/* the scripts in the binary (help.s): scripts/*.rb of the source, run as ekit:NAME */
extern "C"
{
extern const char    scripts_comp[];
extern unsigned int  scripts_comp_size;
}

static const char *  SoftwareRevision = "1.00.44";
/* The C++ objects of BinEdit, CppRegexp, WorkerThread, Smon and OpenXLSX are owned by the
   Application (push()) and deleted when it ends, not by the mruby GC: a WorkerThread or a Smon
   may still run in its own thread when no Ruby value refers to it any more. */
static void mrb_app_owned_free(mrb_state * mrb, void * ptr) { }
const struct mrb_data_type mrb_core_context_type =
{
    "mrb_core_context",         mrb_core_context_free
};
const struct mrb_data_type mrb_bedit_context_type =
{
    "mrb_bedit_context",        mrb_app_owned_free
};
const struct mrb_data_type mrb_cpp_regexp_context_type =
{
    "mrb_cpp_regexp_context",   mrb_app_owned_free
};
const struct mrb_data_type mrb_thread_context_type =
{
    "mrb_cpp_thread_context",   mrb_app_owned_free
};
const struct mrb_data_type mrb_smon_context_type =
{
    "mrb_smon_context",         mrb_app_owned_free
};
const struct mrb_data_type mrb_xlsx_context_type =
{
    "mrb_open_xlsx_context",    mrb_app_owned_free
};

/* -- Application -- */
Application * Application::obj = nullptr;
Application * Application::getObject(mrb_state * mrb)
{
    if(nullptr != Application::obj)
    {
        Application::obj->garbage_collect(mrb);
    }
    return Application::obj;
}

mrb_value Application::core_get_args(mrb_state * mrb, mrb_value self)
{
    mrb_value arry = mrb_ary_new(mrb);
    for(auto & arg : args)
    {
        mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, arg.c_str()));
    }
    return arry;
}

mrb_value Application::core_get_opts(mrb_state * mrb, mrb_value self)
{
    mrb_value hash = mrb_hash_new(mrb);
    if(opts.count("comlist"))          { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "comlist"),          mrb_bool_value(true)); }
    if(opts.count("pipelist"))         { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "pipelist"),         mrb_bool_value(true)); }
    {   /* the times [ms]: an Integer, or a Float with a decimal (1.2) */
        const char * names[] = { "gap", "timer", "timer2", "timer3" };
        for(size_t t_idx = 0; t_idx < 4; t_idx ++)
        {
            size_t us = 0;
            if(!opts.count(names[t_idx]) || !parse_ms(opts[names[t_idx]].as<std::string>(), us)) { continue; }
            mrb_value v = (0 == us % 1000) ? mrb_int_value(mrb, static_cast<mrb_int>(us / 1000)) : mrb_float_value(mrb, us / 1000.0);
            mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, names[t_idx]), v);
        }
    }
    if(opts.count("crc"))              { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "crc"),              mrb_str_new_cstr(mrb, (opts["crc"].as<std::string>()).c_str()));              }
    if(opts.count("crc8"))             { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "crc8"),             mrb_str_new_cstr(mrb, (opts["crc8"].as<std::string>()).c_str()));             }
    if(opts.count("sum"))              { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "sum"),              mrb_str_new_cstr(mrb, (opts["sum"].as<std::string>()).c_str()));              }
    if(opts.count("FLOAT"))            { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "FLOAT"),            mrb_str_new_cstr(mrb, (opts["FLOAT"].as<std::string>()).c_str()));            }
    if(opts.count("float"))            { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "float"),            mrb_str_new_cstr(mrb, (opts["float"].as<std::string>()).c_str()));            }
    if(opts.count("oneline"))          { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "oneline"),          mrb_str_new_cstr(mrb, (opts["oneline"].as<std::string>()).c_str()));          }
    if(opts.count("bin-edit"))         { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "bin-edit"),         mrb_str_new_cstr(mrb, (opts["bin-edit"].as<std::string>()).c_str()));         }
    if(opts.count("makeQR"))           { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "makeQR"),           mrb_str_new_cstr(mrb, (opts["makeQR"].as<std::string>()).c_str()));           }
    if(opts.count("mruby-script"))     { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "mruby-script"),     mrb_str_new_cstr(mrb, (opts["mruby-script"].as<std::string>()).c_str()));     }
    if(opts.count("version"))          { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "version"),          mrb_str_new_cstr(mrb, (opts["version"].as<std::string>()).c_str()));          }
    if(opts.count("help"))             { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "help"),             mrb_str_new_cstr(mrb, (opts["help"].as<std::string>()).c_str()));             }
    if(opts.count("help-misc"))        { mrb_hash_set(mrb, hash, mrb_str_new_cstr(mrb, "help-misc"),        mrb_str_new_cstr(mrb, (opts["help-misc"].as<std::string>()).c_str()));        }
    return hash;
}

mrb_value Application::core_prog(mrb_state * mrb, mrb_value self)
{
    return mrb_str_new_cstr( mrb, prog.c_str() );
}

/* Core.rawkey(true): Core.gets gives the keys as they are typed (no echo, no Enter); false: lines.
   Returns true if the mode is set (false: the input is not a terminal / console). */
mrb_value Application::core_rawkey(mrb_state * mrb, mrb_value self)
{
    mrb_bool on = false;
    mrb_get_args(mrb, "b", &on);
    return mrb_bool_value((nullptr != core) && core->rawkey(on));
}

/* Core.term_size: [rows, columns] of the terminal / console window, nil if the output is not one */
mrb_value Application::core_term_size(mrb_state * mrb, mrb_value self)
{
    int rows = 0, cols = 0;
    if((nullptr != core) && core->term_size(rows, cols))
    {
        mrb_value val[2] = { mrb_int_value(mrb, rows), mrb_int_value(mrb, cols) };
        return mrb_ary_new_from_values(mrb, 2, val);
    }
    return mrb_nil_value();
}

mrb_value Application::core_gets(mrb_state * mrb, mrb_value self)
{
    if( (is_cin_open.load()) && (!is_gets.load()) )
    {
        auto watch_cin = [&]()
        {
            while(is_cin_open.load())
            {
                try
                {
                    if(std::cin.eof())          { is_cin_open.store(false); break; }
                    else if(std::cin.fail())    { is_cin_open.store(false); break; }
                    else
                    {
                        std::string str("");
                        core->gets(str);
                        if(is_cin_open.load())
                        {
                            std::lock_guard<std::mutex> lock(cin_cync.mtx);
                            list_cin.push_back(str);
                            cin_cync.cond.notify_all();
                        }
                    }
                } catch(std::exception & exp)   { is_cin_open.store(false); break; }
            }
            is_gets.store(false);
        };
        is_gets.store(true);
        cin_th= std::thread(watch_cin);
        cin_th.detach();
    }
    SerialMonitor * smon = nullptr;
    BinaryControl * bin  = nullptr;
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if(!mrb_nil_p(proc))
    {
        if(2 == argc)
        {
            smon = get_smon_ptr(argv[0]);
            bin  = get_bedit_ptr(argv[1]);
            if((nullptr != smon) && (nullptr != bin))
                { smon->set_sync(&cin_cync); }
        }
    }
    auto lamda = [&]
    {
        if( !is_cin_open.load() ) { return true; }
        if(0 < list_cin.size())   { return true; }
        if(nullptr != smon)
        {
            if(SerialMonitor::NONE != (smon->refInfo()).state) { return true; }
        }
        return false;
    };
    /* The lock of cin_cync is never held while calling the SerialMonitor (set_sync, read) or
       the block: the time out thread of the SerialMonitor takes its own mutex, then cin_cync's
       (the opposite order would dead lock), and a block that waits on its output (a paused
       terminal) must not stop the GAP events. */
    std::string str("");
    bool key = false;
    std::unique_lock<std::mutex> lock(cin_cync.mtx);
    for(;;)
    {
        /* a line read before the end of the input is still returned */
        cin_cync.cond.wait(lock, lamda);
        if(0 < list_cin.size())
        {
            str = *(list_cin.begin());
            list_cin.pop_front();
            key = true;
            break;
        }
        if( !is_cin_open.load() ) { break; }
        if((nullptr != smon) && (nullptr != bin))
        {
            lock.unlock();
            SerialMonitor::ReciveInfo info = smon->read(*bin);
            if(SerialMonitor::NONE != info.state)
            {
                mrb_value argv[2];
                argv[0] = mrb_int_value(mrb, info.idx);
                argv[1] = mrb_int_value(mrb, info.state);
                mrb_yield_argv(mrb, proc, 2, argv);
            }
            lock.lock();
        }
    }
    lock.unlock();
    if(nullptr != smon) { smon->set_sync(nullptr); }
    if(key) { return mrb_str_new_cstr( mrb, str.c_str() ); }
    return mrb_nil_value();
}

/* Check the result of a script run. Returns true if the next script may run.
   A Ruby `exit` stops with its status; any other exception is printed
   (class, message and file:line backtrace) and stops with status 1. */
bool Application::script_result(mrb_state * mrb, mrbc_context * ctx, int & status)
{
    if(nullptr == mrb->exc) { return true; }
    mrb_value exc = mrb_obj_value(mrb->exc);
    if(MRB_EXC_EXIT_P(mrb->exc))
    {
        status = MRB_EXC_EXIT_STATUS(mrb, mrb_obj_ptr(exc));
    }
    else
    {
        /* syntax errors are already printed by the parser with file:line */
        fflush(stdout);     /* keep the order of script output and the error */
        if((nullptr == ctx) || (0 == ctx->parser_nerr)) { mrb_print_error(mrb); }
        status = 1;
    }
    mrb->exc = nullptr;
    return false;
}

int Application::main(void)
{
    int status = 0;
    {   /* #7: [ms], 0.1 ms steps (-g 1.2); kept in us */
        const char * names[] = { "gap", "timer", "timer2", "timer3" };
        for(size_t t_idx = 0; t_idx < 4; t_idx ++)
        {
            if(!opts.count(names[t_idx])) { continue; }
            auto text = opts[names[t_idx]].as<std::string>();
            if(!parse_ms(text, timer[t_idx]))
            {
                fprintf(stderr, "--%s: not a time in ms: %s (e.g. 30 or 1.2)\n", names[t_idx], text.c_str());
                return 1;
            }
        }
    }
    mrb_state * mrb = mrb_open();
    if( nullptr != mrb )
    {
        mrb_main = mrb;
        /* Class Core */
        struct RClass * core_class = mrb_define_class(mrb, "Core", mrb->object_class);
        mrb_define_module_function(mrb, core_class, "tick",      mrb_guard<mrb_core_tick>,             MRB_ARGS_ANY()     );
        mrb_define_module_function(mrb, core_class, "date",      mrb_guard<mrb_core_date>,             MRB_ARGS_ANY()     );
        mrb_define_module_function(mrb, core_class, "gets",      mrb_guard<mrb_core_gets>,             MRB_ARGS_ANY()     );
        mrb_define_module_function(mrb, core_class, "exists",    mrb_guard<mrb_core_exists>,           MRB_ARGS_ANY()     );
        mrb_define_module_function(mrb, core_class, "timestamp", mrb_guard<mrb_core_file_timestamp>,   MRB_ARGS_ANY()     );
        mrb_define_module_function(mrb, core_class, "makeQR",    mrb_guard<mrb_core_make_qr>,          MRB_ARGS_ANY()     );
        mrb_define_module_function(mrb, core_class, "args",      mrb_guard<mrb_core_get_args>,         MRB_ARGS_NONE()    );
        mrb_define_module_function(mrb, core_class, "opts",      mrb_guard<mrb_core_get_opts>,         MRB_ARGS_NONE()    );
        mrb_define_module_function(mrb, core_class, "prog",      mrb_guard<mrb_core_prog>,             MRB_ARGS_NONE()    );
        mrb_define_module_function(mrb, core_class, "rawkey",    mrb_guard<mrb_core_rawkey>,           MRB_ARGS_REQ(1)    );
        mrb_define_module_function(mrb, core_class, "term_size", mrb_guard<mrb_core_term_size>,        MRB_ARGS_NONE()    );

        /* the other classes: Source/<class>.cpp */
        embkit_init_bedit(mrb);
        embkit_init_regexp(mrb);
        embkit_init_thread(mrb);
        embkit_init_smon(mrb);
        embkit_init_xlsx(mrb);
        embkit_init_device(mrb);

        /* exec mRuby Script */
        extern const uint8_t default_options[];
        mrb_load_irep(mrb, default_options);
        if(!script_result(mrb, nullptr, status))
        {
            /* exit or error in the built-in option handling */
        }
        else if(opts.count("mruby-script"))
        {
            std::string mruby_fnames = opts["mruby-script"].as<std::string>();
            std::regex reg(",");
            /* the scripts in the order given; a PACK.lz4 (ekit pack) gives its .rb files in the order of the names */
            pack::Files scripts;
            for( auto && fname : str_split( mruby_fnames, reg ) )
            {
                if(0 == fname.compare(0, 5, "ekit:"))
                {   /* a script in the binary (scripts/*.rb of the source, e.g. ekit:xymodem.rb) */
                    bool found = false;
                    for(auto & file : pack::decode(scripts_comp, scripts_comp_size, "scripts"))
                    {
                        if(file.first == fname.substr(5)) { scripts.emplace_back(fname, file.second); found = true; }
                    }
                    if(!found)
                    {
                        fprintf(stderr, "no such script in ekit: %s\n", fname.c_str());
                        status = 1;
                        scripts.clear();
                        break;
                    }
                    continue;
                }
                if(pack::has_pack_ext(fname))
                {
                    try
                    {
                        size_t count = 0;
                        for(auto & file : pack::load(fname))
                        {
                            if(pack::is_script(file.first)) { scripts.emplace_back(fname + ":" + file.first, file.second); count ++; }
                        }
                        if(0 == count) { throw std::runtime_error(fname + ": no .rb file in the pack"); }
                    }
                    catch(const std::exception & exp)
                    {
                        fprintf(stderr, "%s\n", exp.what());
                        status = 1;
                        scripts.clear();
                        break;
                    }
                    continue;
                }
                std::ifstream fin(fname);
                if(!fin.is_open())
                {
                    fprintf(stderr, "file open error: %s\n", fname.c_str());
                    status = 1;
                    scripts.clear();
                    break;
                }
                scripts.emplace_back(fname, std::string((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>()));
            }
            for(auto & script : scripts)
            {
                mrbc_context * ctx = mrbc_context_new(mrb);
                mrbc_filename(mrb, ctx, script.first.c_str());
                mrb_load_nstring_cxt(mrb, script.second.data(), script.second.size(), ctx);
                bool next = script_result(mrb, ctx, status);
                mrbc_context_free(mrb, ctx);
                if(!next) { break; }
            }
        }
        else
        {
            extern const uint8_t default_script[];
            mrb_load_irep(mrb, default_script);
            script_result(mrb, nullptr, status);
        }
        mrb_close(mrb);
    }
    return status;
}

/* -- functions for mruby interface -- */
std::string makeQRsvg(const std::string & arg)
{
    const char *text = arg.c_str();
    const qrcodegen::QrCode::Ecc errCorLvl = qrcodegen::QrCode::Ecc::LOW;
    const qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(text, errCorLvl);
    int border = 4;
    if((border * 2) > INT_MAX - qr.getSize())
    {
        throw std::overflow_error("Border too large");
    }
    std::ostringstream sb;
    sb << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    sb << "<!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\"";
    sb <<                                   " \"http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd\">\n";
    sb << "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" viewBox=\"0 0 ";
    sb << (qr.getSize() + border * 2) << " " << (qr.getSize() + border * 2) << "\" stroke=\"none\">\n";
    sb << "  <rect width=\"100%\" height=\"100%\" fill=\"#FFFFFF\"/>\n";
    sb << "  <path d=\"";
    for(int y = 0; y < qr.getSize(); y++)
    {
        for(int x = 0; x < qr.getSize(); x++)
        {
            if(qr.getModule(x, y))
            {
                if(x != 0 || y != 0) { sb << " "; }
                sb << "M" << (x + border) << "," << (y + border) << "h1v1h-1z";
            }
        }
    }
    sb << "\" fill=\"#000000\"/>\n";
    sb << "</svg>\n";
    return sb.str();
}

mrb_value mrb_core_tick(mrb_state* mrb, mrb_value self)
{
    static std::chrono::system_clock::time_point start = std::chrono::system_clock::now();
    auto now = std::chrono::system_clock::now();
    auto temp = start;
    start = now;
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if(1 == argc)
    {
        switch(mrb_type(argv[0]))
        {
        case MRB_TT_INTEGER:
            if(0 == mrb_integer(argv[0]))
            {
                auto tick = std::chrono::duration_cast<std::chrono::microseconds>(now-temp).count();
                return mrb_int_value(mrb, tick);
            }
            break;
        case MRB_TT_STRING:
            {
                std::string arg(RSTRING_CSTR(mrb, argv[0]));
                if(arg == "us")
                {
                    auto tick = std::chrono::duration_cast<std::chrono::microseconds>(now-temp).count();
                    return mrb_int_value(mrb, tick);
                }
            }
            break;
        default:
            break;
        }
    }
    auto tick = std::chrono::duration_cast<std::chrono::milliseconds>(now - temp).count();
    return mrb_int_value( mrb, tick);
}

mrb_value mrb_core_date(mrb_state* mrb, mrb_value self)
{
    std::stringstream date;
    auto now = std::chrono::system_clock::now();
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
#if 0
// MXE Build Error
    if((1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])))
    {
        //std::string time_zone("Asia/Tokyo");
        std::string time_zone(RSTRING_CSTR(mrb, argv[0]));
        auto tz = std::chrono::locate_zone(time_zone);
        auto ltime = tz->to_local(now);
        std::time_t time = std::chrono::system_clock::to_time_t(tz->to_sys(ltime));
        std::tm * lt = std::localtime(&time);
        uint64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        date << lt->tm_year+1900;
        date << "/" << std::setfill('0') << std::right << std::setw(2) << lt->tm_mon + 1;
        date << "/" << std::setfill('0') << std::right << std::setw(2) << lt->tm_mday;
        date << " " << std::setfill('0') << std::right << std::setw(2) << lt->tm_hour;
        date << ":" << std::setfill('0') << std::right << std::setw(2) << lt->tm_min;
        date << ":" << std::setfill('0') << std::right << std::setw(2) << lt->tm_sec;
        date << "." << std::setfill('0') << std::right << std::setw(3) << (ms % 1000);
        return mrb_str_new_cstr(mrb, (date.str()).c_str());
    }
#endif
    if((1 == argc) && (mrb_float_p(argv[0]) || mrb_integer_p(argv[0])))
    {   /* #32: Core.date(sec): this time (Smon#time, Time.now.to_f) in place of now */
        const double sec = mrb_float_p(argv[0]) ? mrb_float(argv[0]) : static_cast<double>(mrb_integer(argv[0]));
        now = std::chrono::system_clock::time_point(std::chrono::duration_cast<std::chrono::system_clock::duration>(
                  std::chrono::microseconds(static_cast<long long>(sec * 1000000.0 + 0.5))));
    }
    std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm * lt = std::localtime(&time);
    uint64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    date << lt->tm_year+1900;
    date << "/" << std::setfill('0') << std::right << std::setw(2) << lt->tm_mon + 1;
    date << "/" << std::setfill('0') << std::right << std::setw(2) << lt->tm_mday;
    date << " " << std::setfill('0') << std::right << std::setw(2) << lt->tm_hour;
    date << ":" << std::setfill('0') << std::right << std::setw(2) << lt->tm_min;
    date << ":" << std::setfill('0') << std::right << std::setw(2) << lt->tm_sec;
    date << "." << std::setfill('0') << std::right << std::setw(3) << (ms % 1000);
    return mrb_str_new_cstr(mrb, (date.str()).c_str());
}

mrb_value mrb_core_gets(mrb_state* mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->core_gets(mrb, self);
        return result;
    }
    return self;
}

mrb_value mrb_core_exists(mrb_state* mrb, mrb_value self)
{
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if(1==argc)
    {
        switch(mrb_type(argv[0]))
        {
        case MRB_TT_STRING:
            {
                std::string fname( RSTRING_CSTR(mrb, argv[0]) );
                return mrb_bool_value( std::filesystem::exists(fname) );
            }
            break;
        case MRB_TT_ARRAY:
            {
                mrb_value item;
                while( !mrb_nil_p( item = mrb_ary_shift(mrb, argv[0])) )
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        std::string fname( RSTRING_CSTR(mrb, item) );
                        if( !std::filesystem::exists(fname))
                        {
                            return mrb_bool_value(false);
                        }
                    }
                    else
                    {
                        return mrb_bool_value(false);
                    }
                }
                return mrb_bool_value(true);
            }
            break;
        default:
            break;
        }
    }
    for(auto idx=0; idx < argc; idx++)
    {
        if(MRB_TT_STRING == mrb_type(argv[idx]))
        {
            std::string fname( RSTRING_CSTR(mrb, argv[idx]) );
            if( !std::filesystem::exists(fname))
            {
                return mrb_bool_value(false);
            }
        }
        else
        {
            return mrb_bool_value(false);
        }
    }
    return mrb_bool_value(true);
}

/**
 * last write time of the file as ctime() string
 * (throws std::filesystem::filesystem_error like boost::filesystem::last_write_time)
 */
static std::string file_timestamp(const std::string & path)
{
    struct stat st;
    if(0 != ::stat(path.c_str(), &st))
    {
        throw std::filesystem::filesystem_error("last_write_time", path, std::error_code(errno, std::generic_category()));
    }
    time_t ftime = st.st_mtime;
    std::ostringstream timestamp;
    timestamp << ctime(&ftime);
    return timestamp.str();
}

mrb_value mrb_core_file_timestamp(mrb_state* mrb, mrb_value self)
{
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if(1 == argc)
    {
        switch(mrb_type(argv[0]))
        {
        case MRB_TT_STRING:
            {
                std::string path( RSTRING_CSTR(mrb, argv[0]) );
                return mrb_str_new_cstr(mrb, file_timestamp(path).c_str());
            }
            break;
        case MRB_TT_ARRAY:
            {
                mrb_value arry = mrb_ary_new(mrb);
                mrb_value item;
                while( !mrb_nil_p( item = mrb_ary_shift(mrb, argv[0])) )
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        std::string path( RSTRING_CSTR(mrb, item) );
                        mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, file_timestamp(path).c_str()));
                    }
                    else
                    {
                        mrb_ary_push(mrb, arry, mrb_nil_value());
                    }

                }
                return arry;
            }
            break;
        default:
            break;
        }
    }
    mrb_value arry = mrb_ary_new(mrb);
    for(auto idx=0; idx < argc; idx++)
    {
        if(MRB_TT_STRING == mrb_type(argv[idx]))
        {
            std::string path( RSTRING_CSTR(mrb, argv[idx]) );
            mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, file_timestamp(path).c_str()));
        }
        else
        {
            mrb_ary_push(mrb, arry, mrb_nil_value());
        }
    }
    return arry;
}

mrb_value mrb_core_make_qr(mrb_state* mrb, mrb_value self)
{
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if((1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])))
    {
        std::string arg( RSTRING_CSTR(mrb, argv[0]) );
        if(0 < arg.size())
        {
            auto qr_code = makeQRsvg(arg);
            return mrb_str_new_cstr(mrb, qr_code.c_str());
        }
    }
    return mrb_nil_value();
}

mrb_value mrb_core_get_args(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->core_get_args(mrb, self);
        return result;
    }
    return self;
}

mrb_value mrb_core_get_opts(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->core_get_opts(mrb, self);
        return result;
    }
    return self;
}

mrb_value mrb_core_prog(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->core_prog(mrb, self);
        return result;
    }
    return mrb_nil_value();
}
mrb_value mrb_core_rawkey(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj) { return obj->core_rawkey(mrb, self); }
    return mrb_false_value();
}

mrb_value mrb_core_term_size(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj) { return obj->core_term_size(mrb, self); }
    return mrb_nil_value();
}

static void mrb_core_context_free(mrb_state * mrb, void * ptr)
{
}

/* -------- << Program Main >>-------- */
extern "C"
{
extern const char    help_comp[];
extern unsigned int  help_comp_size;
}

/* options of the smon command line; the ekit sub commands set the same names */
CmdOptions smon_options(const std::string & caption)
{
    CmdOptions desc(caption);
    desc.add("comlist",          CmdOptions::NoArg,  "print com port list"                             )
        .add("pipelist",         CmdOptions::NoArg,  "print pipe name list"                            )
        .add("gap,g",            CmdOptions::String, "time out tick. Default   30 ( 30 [ms]; 0.1 ms steps, e.g. 1.2)")
        .add("timer,t",          CmdOptions::String, "time out tick. Default  300 (300 [ms])"          )
        .add("timer2",           CmdOptions::String, "time out tick. Default  500 (500 [ms])"          )
        .add("timer3",           CmdOptions::String, "time out tick. Default 1000 (  1 [s])"           )
        .add("crc,c",            CmdOptions::String, "calclate modbus RTU CRC"                         )
        .add("crc8",             CmdOptions::String, "calclate CRC8"                                   )
        .add("sum,s",            CmdOptions::String, "calclate checksum of XOR"                        )
        .add("FLOAT,F",          CmdOptions::String, "hex to float value"                              )
        .add("float,f",          CmdOptions::String, "litle endian hex to float value"                 )
        .add("oneline,1",        CmdOptions::NoArg,  "1 line command"                                  )
        .add("bin-edit,2",       CmdOptions::NoArg,  "binary command editor"                           )
        .add("makeQR,3",         CmdOptions::String, "make QR code of svg"                             )
        .add("mruby-script,m",   CmdOptions::String, "execute mruby script"                            )
        .add("version,v",        CmdOptions::NoArg,  "print version"                                   )
        .add("help,h",           CmdOptions::NoArg,  "help"                                            )
        .add("help-misc",        CmdOptions::NoArg,  "display of exsample and commet, ext class ...etc");
    return desc;
}

void print_version(const std::string & name)
{
    std::cout << name << " Revision " << SoftwareRevision << std::endl;
    std::cout << "    mruby Revision " MRUBY_VERSION << std::endl;
    std::cout << "    OpenXLSX Revision " EMBKIT_OPENXLSX_VERSION << std::endl;
    std::cout << "    QR-Code-generator Revision " EMBKIT_QRCODE_VERSION << std::endl;
    std::cout << "    lz4 Revision " LZ4_VERSION_STRING << std::endl;
    std::cout << "    Monocypher Revision " EMBKIT_MONO_VERSION << std::endl;
    std::cout << gitdiff::library_versions();
}

const char * software_revision(void)
{
    return SoftwareRevision;
}

/* examples and the mruby test script (help.txt + test1.rb, LZ4 compressed in the binary) */
void print_help_misc(void)
{
    std::vector<unsigned char> text(10*1024*1024);
    auto size = LZ4_decompress_safe(reinterpret_cast<const char *>(help_comp), reinterpret_cast<char *>(&(text[0])), help_comp_size, text.size());
    if(size < 0) { size = 0; }
    text[size] = '\0';
    std::cout << &(text[0]) << std::endl;
}

/* run the application (built-in scripts and mruby) with the options of smon_options() */
int run_application(const std::string & program, const CmdOptions & opts)
{
    std::vector<std::string> arg(opts.positional().begin(), opts.positional().end());
    /* Core.prog: a path that still runs the binary after a script changes the directory.
       Windows finds a bare name ("ekit.exe") in the current directory, so the exe path is used
       (ANSI, as IO.popen runs it with CreateProcessA). On Linux a bare name came from the PATH
       and still works; a relative path gets the current directory (symbolic links are kept:
       smon stays smon). */
    std::string prog(program);
#if defined(_WIN32)
    {
        char path[MAX_PATH * 2];
        DWORD len = GetModuleFileNameA(NULL, path, sizeof(path));
        if((0 < len) && (len < sizeof(path))) { prog.assign(path, len); }
    }
#else
    if((std::string::npos != prog.find('/')) && ('/' != prog[0]))
    {
        char * cwd = getcwd(nullptr, 0);
        if(nullptr != cwd)
        {
            prog = std::string(cwd) + "/" + prog;
            std::free(cwd);
        }
    }
#endif
    Application app(prog, opts, arg);
    return app.main();
}

/* the command name: file name without the directory and ".exe", in lower case */
std::string invoked_name(const char * argv0)
{
    std::string name = std::filesystem::path(argv0).filename().string();
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return std::tolower(c); });
    if((4 < name.size()) && (".exe" == name.substr(name.size() - 4))) { name.resize(name.size() - 4); }
    return name;
}

/* smon: the command line of the old smon */
static int smon_main(int argc, char * argv[])
{
    CmdOptions desc = smon_options("smon.exe [Options]");
    desc.parse(argc, argv);
    if(desc.count("version"))
    {
        print_version("smon");
        return 0;
    }
    if(desc.count("help") || desc.count("help-misc"))
    {
        std::cout << "smon Revision " << SoftwareRevision << std::endl;
        std::cout << std::endl;
        std::cout << desc << std::endl;
        if(desc.count("help-misc")) { print_help_misc(); }
        return 0;
    }
    return run_application(argv[0], desc);
}

/* one binary: called as smon (or smon-*) it takes the old command line, else it is ekit */
int main(int argc, char * argv[])
{
    try
    {
        auto name = invoked_name(argv[0]);
        if(0 == name.compare(0, 4, "smon")) { return smon_main(argc, argv); }
        return ekit_main(argc, argv);
    }
    catch(std::exception & exp) { std::cerr << "exception: " << exp.what() << std::endl; }
    catch(...)                  { std::cerr << "unknown exception" << std::endl;         }
    return 1;
}
