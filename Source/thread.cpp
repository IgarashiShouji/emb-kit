/**
 * embkit (smon)
 *
 * @file    thread.cpp
 * @brief   WorkerThread class
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "embkit.hpp"

static mrb_value mrb_thread_initialize(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_state(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_start(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_wait(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_notify(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_sync(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_join(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_stop(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_fifo_push(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_fifo_pop(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_fifo_len(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_fifo_wait(mrb_state * mrb, mrb_value self);
static mrb_value mrb_thread_ms_sleep(mrb_state * mrb, mrb_value self);

mrb_value Application::thread_init(mrb_state * mrb, mrb_value self)
{
    std::lock_guard<std::mutex> lock(mtx_init);
    WorkerThread * th_ctrl = new WorkerThread();
    mrb_data_init(self, th_ctrl, &mrb_thread_context_type);
    th_ctrl->start(mrb, self);
    return self;
}

mrb_value mrb_thread_initialize(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->thread_init(mrb, self);
        return result;
    }
    return mrb_nil_value();
}

mrb_value mrb_thread_state(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { return mrb_fixnum_value(th_ctrl->get_state()); }
    return mrb_nil_value();
}
mrb_value mrb_thread_start(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl ) { th_ctrl->start(mrb, self); }
    return mrb_nil_value();
}
mrb_value mrb_thread_wait(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { th_ctrl->wait(mrb); }
    return mrb_nil_value();
}
mrb_value mrb_thread_notify(mrb_state * mrb, mrb_value self)
{
    mrb_value proc;
    mrb_get_args(mrb, "&", &proc);
    if(!mrb_nil_p(proc))
    {
        WorkerThread * th_ctrl = static_cast<WorkerThread * >(DATA_PTR(self));
        if(nullptr != th_ctrl)
        {
            auto result = th_ctrl->notify(mrb, proc);
            return result;
        }
        th_ctrl->notify();
        return mrb_bool_value(true);
    }
    return mrb_nil_value();
}
mrb_value mrb_thread_sync(mrb_state * mrb, mrb_value self)
{
    mrb_value proc;
    mrb_get_args(mrb, "&", &proc);
    if (!mrb_nil_p(proc))
    {
        WorkerThread * th_ctrl = static_cast<WorkerThread * >(DATA_PTR(self));
        if(nullptr != th_ctrl)
        {
            auto result = th_ctrl->sync(mrb, proc);
            return result;
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_thread_join(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { th_ctrl->join(); }
    return mrb_nil_value();
}
mrb_value mrb_thread_stop(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { th_ctrl->stop(mrb); }
    return mrb_nil_value();
}
mrb_value mrb_thread_fifo_push(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { return th_ctrl->fifo_push(mrb, self); }
    return mrb_nil_value();
}
mrb_value mrb_thread_fifo_pop(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { return th_ctrl->fifo_pop(mrb, self); }
    return mrb_nil_value();
}
mrb_value mrb_thread_fifo_len(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { return th_ctrl->fifo_len(mrb, self); }
    return mrb_nil_value();
}
mrb_value mrb_thread_fifo_wait(mrb_state * mrb, mrb_value self)
{
    WorkerThread * th_ctrl = static_cast<WorkerThread *>(DATA_PTR(self));
    if(nullptr != th_ctrl) { return th_ctrl->fifo_wait(mrb, self); }
    return mrb_nil_value();
}
static mrb_value mrb_thread_ms_sleep(mrb_state * mrb, mrb_value self)
{
    mrb_int tick = 0;
    mrb_get_args(mrb, "i", &tick);
    std::this_thread::sleep_for(std::chrono::milliseconds(tick));
    return mrb_nil_value();
}

/* -------- << class WorkerThread >>-------- */
WorkerThread::~WorkerThread(void)
{
    std::lock_guard<std::mutex> lock(mtx);
    if(nullptr != this->mrb)
    {
        mrb_close(this->mrb);
        this->mrb = nullptr;
    }
}
bool WorkerThread::start(mrb_state * mrb, mrb_value self)
{
    bool result = false;
    std::unique_lock<std::mutex> lock(mtx);
    if(nullptr == this->mrb)
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "&*", &proc, &argv, &argc);
        if(!mrb_nil_p(proc))
        {
            this->loop_cnt = 0;
            if((1==argc) && (MRB_TT_INTEGER == mrb_type(argv[0])))
            {
                loop_cnt = mrb_integer(argv[0]);
            }
            result = true;
            state = Wakeup;
            std::thread temp(&WorkerThread::run_context, this, 0);
            th_ctrl.swap(temp);
            auto lamda = [this]
            {
                if(state == Wakeup) { return false; }
                return true;
            };
            state = Wakeup;
            cond.wait(lock, lamda);
            result = true;
        }
    }
    return result;
}
void WorkerThread::run_context(size_t id)
{
    std::unique_lock<std::mutex> lock(mtx);
    this->mrb = mrb_open();
    if(nullptr != this->mrb)
    {
        state = Run;
        cond.notify_all();

        size_t cnt = 0;
        while((Run == state) &&((0==loop_cnt) || (cnt < loop_cnt)))
        {
            auto lamda = [this]
            {
                if(Run      == state) { return true; }
                if(WaitStop == state) { return true; }
                return false;
            };
            mrb_value argv[1];
            argv[0] = mrb_int_value(mrb, cnt);
            cond.wait(lock, lamda);
            lock.unlock();
            mrb_yield_argv(this->mrb, proc, 1, argv);
            lock.lock();
            cnt ++;
        }
        mrb_close(this->mrb);
        this->mrb = nullptr;
    }
    state = Stop;
    cond.notify_all();
    th_ctrl.detach();
}
void WorkerThread::join(void)
{
    auto lamda = [this]
    {
        if(Stop == state) { return true; }
        return false;
    };
    std::unique_lock<std::mutex> lock(mtx);
    cond.wait(lock, lamda);
}
void WorkerThread::wait(mrb_state * mrb)
{
    auto lamda = [this, &mrb]
    {
        if(Run      == state) { return true; }
        if(WaitStop == state) { return true; }
        if(Stop     == state) { return true; }
        return false;
    };
    std::unique_lock<std::mutex> lock(mtx);
    state = Wait;
    cond.wait(lock, lamda);
    mrb_value proc; mrb_get_args(this->mrb, "&", &proc);
    if(!mrb_nil_p(proc))
    {
        mrb_yield_argv(mrb, proc, 0, NULL);
    }
}
void WorkerThread::stop(mrb_state * mrb)
{
    std::lock_guard<std::mutex> lock(mtx);
    switch(state)
    {
    case Wakeup:
    case Run:
    case Wait:
        state = WaitStop;
        break;
    case WaitStop:
        break;
    case Stop:
    default:
        state = Stop;
        break;
    }
    cond.notify_all();
}
mrb_value WorkerThread::fifo_push(mrb_state * mrb, mrb_value self)
{
    FifoItem item; item.len = 0; item.data = nullptr;
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    switch(argc)
    {
    case 1:
        if(MRB_TT_STRING == mrb_type(argv[0]))
        {
            std::string str(RSTR_PTR(mrb_str_ptr(argv[0])));
            item.str  = str;
            std::lock_guard<std::mutex> lock(mtx_fifo);
            fifo.push_back(item);
            cond_fifo.notify_all();
            return mrb_bool_value(true);
        }
        else
        {
            BinaryControl * bin = get_bedit_ptr(argv[0]);
            if(nullptr != bin)
            {
                item.data = bin->ptr();
                item.len  = bin->size();
                bin->attach(nullptr, 0);
                std::lock_guard<std::mutex> lock(mtx_fifo);
                fifo.push_back(item);
                cond_fifo.notify_all();
                return mrb_bool_value(true);
            }
        }
        break;
    case 2:
        if(MRB_TT_STRING == mrb_type(argv[0]))
        {
            BinaryControl * bin = get_bedit_ptr(argv[1]);
            if(nullptr != bin)
            {
                std::string str(RSTR_PTR(mrb_str_ptr(argv[0])));
                item.str  = str;
                item.data = bin->ptr();
                item.len  = bin->size();
                bin->attach(nullptr, 0);
                std::lock_guard<std::mutex> lock(mtx_fifo);
                fifo.push_back(item);
                cond_fifo.notify_all();
                return mrb_bool_value(true);
            }
        }
        break;
    default:
        break;
    }
    return mrb_bool_value(false);
}
mrb_value WorkerThread::fifo_pop(mrb_state * mrb, mrb_value self)
{
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if(1==argc)
    {
        BinaryControl * bin = get_bedit_ptr(argv[0]);
        if(nullptr != bin)
        {
            std::lock_guard<std::mutex> lock(mtx_fifo);
            cond_fifo.notify_all();
            if(0<fifo.size())
            {
                auto item = *(fifo.begin());
                fifo.pop_front();
                if(0 < item.len)
                {
                    bin->attach(item.data, item.len);
                }
                return mrb_str_new_cstr(mrb, item.str.c_str());
            }
        }
    }
    return mrb_str_new_cstr(mrb, "");
}
mrb_value WorkerThread::fifo_len(mrb_state * mrb, mrb_value self)
{
    std::lock_guard<std::mutex> lock(mtx_fifo);
    auto len = fifo.size();
    return mrb_int_value(mrb, len);
}
mrb_value WorkerThread::fifo_wait(mrb_state * mrb, mrb_value self)
{
    auto lamda = [&]
    {
        if(0<fifo.size()) { return true; }
        return false;
    };
    std::unique_lock<std::mutex> lock(mtx_fifo);
    cond_fifo.wait(lock, lamda);
    auto len = fifo.size();
    return mrb_int_value(mrb, len);
}


void embkit_init_thread(mrb_state * mrb)
{
    /* Class Thread */
    struct RClass * thread_class = mrb_define_class(mrb, "WorkerThread", mrb->object_class);
    MRB_SET_INSTANCE_TT(thread_class, MRB_TT_CDATA);
    mrb_define_const(mrb, thread_class, "STOP",      mrb_fixnum_value(WorkerThread::Stop)     );
    mrb_define_const(mrb, thread_class, "WAKEUP",    mrb_fixnum_value(WorkerThread::Wakeup)   );
    mrb_define_const(mrb, thread_class, "RUN",       mrb_fixnum_value(WorkerThread::Run)      );
    mrb_define_const(mrb, thread_class, "WAIT_JOIN", mrb_fixnum_value(WorkerThread::WaitStop) );
    mrb_define_module_function( mrb, thread_class, "ms_sleep", mrb_guard<mrb_thread_ms_sleep>, MRB_ARGS_ANY()     );
    mrb_define_method(mrb, thread_class, "initialize",  mrb_guard<mrb_thread_initialize>,      MRB_ARGS_NONE()   );
    mrb_define_method(mrb, thread_class, "state",       mrb_guard<mrb_thread_state>,           MRB_ARGS_ANY()    );
    mrb_define_method(mrb, thread_class, "start",       mrb_guard<mrb_thread_start>,           MRB_ARGS_ANY()    );
    mrb_define_method(mrb, thread_class, "wait",        mrb_guard<mrb_thread_wait>,            MRB_ARGS_NONE()   );
    mrb_define_method(mrb, thread_class, "notify",      mrb_guard<mrb_thread_notify>,          MRB_ARGS_NONE()   );
    mrb_define_method(mrb, thread_class, "synchronize", mrb_guard<mrb_thread_sync>,            MRB_ARGS_NONE()   );
    mrb_define_method(mrb, thread_class, "join",        mrb_guard<mrb_thread_join>,            MRB_ARGS_ANY()    );
    mrb_define_method(mrb, thread_class, "stop",        mrb_guard<mrb_thread_stop>,            MRB_ARGS_NONE()   );
    mrb_define_method(mrb, thread_class, "fifo_push",   mrb_guard<mrb_thread_fifo_push>,       MRB_ARGS_ANY()    );
    mrb_define_method(mrb, thread_class, "fifo_pop",    mrb_guard<mrb_thread_fifo_pop>,        MRB_ARGS_ANY()    );
    mrb_define_method(mrb, thread_class, "fifo_len",    mrb_guard<mrb_thread_fifo_len>,        MRB_ARGS_NONE()   );
    mrb_define_method(mrb, thread_class, "fifo_wait",   mrb_guard<mrb_thread_fifo_wait>,       MRB_ARGS_NONE()   );
}
