/**
 * embkit (smon)
 *
 * @file    regexp.cpp
 * @brief   CppRegexp class
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "embkit.hpp"

static mrb_value mrb_cppregexp_reg_match(mrb_state* mrb, mrb_value self);
static mrb_value mrb_cppregexp_reg_grep(mrb_state* mrb, mrb_value self);
static mrb_value mrb_cppregexp_reg_replace(mrb_state* mrb, mrb_value self);
static mrb_value mrb_cppregexp_reg_split(mrb_state* mrb, mrb_value self);
static mrb_value mrb_cppregexp_reg_select(mrb_state* mrb, mrb_value self);
static mrb_value mrb_cppregexp_initialize(mrb_state * mrb, mrb_value self);
static mrb_value mrb_cppregexp_length(mrb_state * mrb, mrb_value self);
static mrb_value mrb_cppregexp_match(mrb_state * mrb, mrb_value self);
static mrb_value mrb_cppregexp_grep(mrb_state * mrb, mrb_value self);
static mrb_value mrb_cppregexp_replace(mrb_state * mrb, mrb_value self);
static mrb_value mrb_cppregexp_split(mrb_state * mrb, mrb_value self);
static mrb_value mrb_cppregexp_select(mrb_state * mrb, mrb_value self);

mrb_value Application::cppregexp_init(mrb_state * mrb, mrb_value self)
{
    std::lock_guard<std::mutex> lock(mtx_init);
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    CppRegexp * regexp = nullptr;
    std::list<std::string> arg;
    mrb_value item;
    switch(argc)
    {
    case 1:
        switch(mrb_type(argv[0]))
        {
        case MRB_TT_STRING:
            regexp = new CppRegexp( RSTRING_CSTR(mrb, argv[0]) );
            break;
        case MRB_TT_ARRAY:
            while( !mrb_nil_p( item = mrb_ary_shift(mrb, argv[0])) )
            {
                if(MRB_TT_STRING == mrb_type(item))
                {
                    std::string str( RSTRING_CSTR(mrb, item) );
                    arg.push_back( str );
                }
            }
            regexp = new CppRegexp( arg );
            break;
        }
        break;
    default:
        for(auto idx = 0; idx < argc; idx ++)
        {
            if(MRB_TT_STRING == mrb_type(argv[idx]))
            {
                std::string str( RSTRING_CSTR(mrb, argv[idx]) );
                arg.push_back( str );
            }
            regexp = new CppRegexp( arg );
        }
        break;
    }
    if(nullptr == regexp) { regexp = new CppRegexp(); }
    mrb_data_init(self, regexp, &mrb_cpp_regexp_context_type);
    push(regexp);
    return self;
}

static mrb_value mrb_cppregexp_reg_match(mrb_state* mrb, mrb_value self)
{
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if(2 <= argc)
    {
        auto type = mrb_type(argv[0]);
        if((MRB_TT_STRING == type) || (MRB_TT_ARRAY == type))
        {
            std::list<std::string> text;
            mrb_value item;
            for(auto idx = 1; idx < argc; idx ++)
            {
                switch(mrb_type(argv[idx]))
                {
                case MRB_TT_STRING:
                    text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                    break;
                case MRB_TT_ARRAY:
                    while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                    {
                        if(MRB_TT_STRING == mrb_type(item))
                        {
                            text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                        }
                    }
                    break;
                default:
                    break;
                }
            }
            CppRegexp reg(text);
            switch(type)
            {
            case MRB_TT_STRING:
                if(reg.match(std::string(RSTRING_CSTR(mrb, argv[0]))))
                {
                    return mrb_bool_value(true);
                }
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[0])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        std::string str(RSTRING_CSTR(mrb, item));
                        if(reg.match(str))
                        {
                            return mrb_bool_value(true);
                        }
                    }
                }
                break;
            default:
                break;
            }
        }
    }
    return mrb_bool_value(false);
}
static mrb_value mrb_cppregexp_reg_grep(mrb_state* mrb, mrb_value self)
{
    auto arry = mrb_ary_new(mrb);
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if(2 <= argc)
    {
        std::list<std::string> text;
        mrb_value item;
        for(auto idx = 1; idx < argc; idx ++)
        {
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        std::string str(RSTRING_CSTR(mrb, item));
                        text.push_back(str);
                    }
                }
                break;
            default:
                break;
            }
        }
        CppRegexp reg(text);
        text.clear();
        switch(mrb_type(argv[0]))
        {
        case MRB_TT_STRING:
            text.push_back(std::string(RSTRING_CSTR(mrb, argv[0])));
            break;
        case MRB_TT_ARRAY:
            while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[0])))
            {
                if(MRB_TT_STRING == mrb_type(item))
                {
                    std::string str(RSTRING_CSTR(mrb, item));
                    text.push_back(str);
                }
            }
            break;
        default:
            break;
        }
        for(auto & item : reg.grep(text))
        {
            mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, item.c_str()));
        }
    }
    return arry;
}
static mrb_value mrb_cppregexp_reg_replace(mrb_state* mrb, mrb_value self)
{
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if(  (3 == argc)
      && (MRB_TT_STRING == mrb_type(argv[0]))
      && (MRB_TT_STRING == mrb_type(argv[1]))
      && (MRB_TT_STRING == mrb_type(argv[2])))
    {
        std::list<std::string> text;
        text.push_back(RSTRING_CSTR(mrb, argv[0]));
        CppRegexp reg(RSTRING_CSTR(mrb, argv[1]));
        reg.replace(text, RSTRING_CSTR(mrb, argv[2]));
        for(auto & item : text)
        {
            return mrb_str_new_cstr(mrb, item.c_str());
        }
    }
    auto arry = mrb_ary_new(mrb);
    if((3 <= argc) && (MRB_TT_STRING == mrb_type(argv[1])))
    {
        auto str_replace = RSTRING_CSTR(mrb, argv[1]);
        std::list<std::string> text;
        mrb_value item;
        for(auto idx = 2; idx < argc; idx ++)
        {
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                    }
                }
                break;
            default:
                break;
            }
        }
        CppRegexp reg(text);
        text.clear();
        switch(mrb_type(argv[0]))
        {
        case MRB_TT_STRING:
            text.push_back(std::string(RSTRING_CSTR(mrb, argv[0])));
            break;
        case MRB_TT_ARRAY:
            while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[0])))
            {
                if(MRB_TT_STRING == mrb_type(item))
                {
                    std::string str(RSTRING_CSTR(mrb, item));
                    text.push_back(str);
                }
            }
            break;
        default:
            break;
        }
        reg.replace(text, str_replace);
        for(auto & item : text)
        {
            mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, item.c_str()));
        }
    }
    return arry;
}
static mrb_value mrb_cppregexp_reg_split(mrb_state* mrb, mrb_value self)
{
    auto arry = mrb_ary_new(mrb);
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if((2 <= argc) && (MRB_TT_STRING == mrb_type(argv[0])))
    {
        std::string str(RSTRING_CSTR(mrb, argv[0]));
        std::list<std::string> text;
        mrb_value item;
        for(auto idx = 1; idx < argc; idx ++)
        {
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                    }
                }
                break;
            default:
                break;
            }
        }
        CppRegexp reg(text);
        for(auto & item : reg.split(str))
        {
            mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, item.c_str()));
        }
    }
    return arry;
}
static mrb_value mrb_cppregexp_reg_select(mrb_state* mrb, mrb_value self)
{
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if((2 <= argc) && (MRB_TT_STRING == mrb_type(argv[0])))
    {
        std::string str(RSTRING_CSTR(mrb, argv[0]));
        std::list<std::string> text;
        mrb_value item;
        for(auto idx = 1; idx < argc; idx ++)
        {
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                    }
                }
                break;
            default:
                break;
            }
        }
        CppRegexp reg(text);
        return mrb_int_value(mrb, reg.select(RSTRING_CSTR(mrb, argv[0])));
    }
    return mrb_nil_value();
}
mrb_value mrb_cppregexp_initialize(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->cppregexp_init(mrb, self);
        return result;
    }
    return mrb_nil_value();
}
mrb_value mrb_cppregexp_length(mrb_state * mrb, mrb_value self)
{
    CppRegexp * reg = static_cast<CppRegexp *>(DATA_PTR(self));
    if(nullptr != reg)
    {
        return mrb_int_value(mrb, reg->length());
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_cppregexp_match(mrb_state * mrb, mrb_value self)
{
    CppRegexp * reg = static_cast<CppRegexp *>(DATA_PTR(self));
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if((nullptr != reg) && (1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])))
    {
        if(reg->match(RSTRING_CSTR(mrb, argv[0])))
        {
            return mrb_bool_value(true);
        }
        return mrb_bool_value(false);
    }
    mrb_value result = mrb_ary_new(mrb);
    if(nullptr != reg)
    {
        std::list<std::string> text;
        mrb_value item;
        for(auto idx = 0; idx < argc; idx ++)
        {
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                    }
                }
                break;
            default:
                break;
            }
        }
        for(auto & item : reg->match(text))
        {
            mrb_ary_push(mrb, result, mrb_str_new_cstr(mrb, item.c_str()));
        }
    }
    return result;
}
mrb_value mrb_cppregexp_grep(mrb_state * mrb, mrb_value self)
{
    mrb_value result = mrb_ary_new(mrb);
    CppRegexp * reg = static_cast<CppRegexp *>(DATA_PTR(self));
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if((nullptr != reg) && (0 < argc))
    {
        std::list<std::string> text;
        for(auto idx = 0; idx < argc; idx ++)
        {
            mrb_value item;
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                    }
                }
                break;
            default:
                break;
            }
        }
        for(auto & item : reg->grep(text))
        {
            mrb_ary_push(mrb, result, mrb_str_new_cstr(mrb, item.c_str()));
        }
    }
    return result;
}
mrb_value mrb_cppregexp_replace(mrb_state * mrb, mrb_value self)
{
    mrb_value result = mrb_ary_new(mrb);
    CppRegexp * reg = static_cast<CppRegexp *>(DATA_PTR(self));
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    if((nullptr != reg) && (2 <= argc))
    {
        const char * rep = RSTRING_CSTR(mrb, argv[0]);
        std::list<std::string> text;
        for(auto idx = 1; idx < argc; idx ++)
        {
            mrb_value item;
            switch(mrb_type(argv[idx]))
            {
            case MRB_TT_STRING:
                text.push_back(std::string(RSTRING_CSTR(mrb, argv[idx])));
                break;
            case MRB_TT_ARRAY:
                while(!mrb_nil_p(item = mrb_ary_shift(mrb, argv[idx])))
                {
                    if(MRB_TT_STRING == mrb_type(item))
                    {
                        text.push_back(std::string(RSTRING_CSTR(mrb, item)));
                    }
                }
                break;
            default:
                break;
            }
        }
        reg->replace(text, rep);
        for(auto & item : text)
        {
            mrb_ary_push(mrb, result, mrb_str_new_cstr(mrb, item.c_str()));
        }
    }
    return result;
}
mrb_value mrb_cppregexp_select(mrb_state * mrb, mrb_value self)
{
    CppRegexp * reg = static_cast<CppRegexp *>(DATA_PTR(self));
    if(nullptr != reg)
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if((1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])))
        {
            return mrb_int_value(mrb, reg->select(RSTRING_CSTR(mrb, argv[0])));
        }
        return mrb_int_value(mrb, reg->length());
    }
    return mrb_nil_value();
}
mrb_value mrb_cppregexp_split(mrb_state * mrb, mrb_value self)
{
    mrb_value arry = mrb_ary_new(mrb);
    CppRegexp * reg = static_cast<CppRegexp *>(DATA_PTR(self));
    if(nullptr != reg)
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if((1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])))
        {
            std::string str(RSTRING_CSTR(mrb, argv[0]));
            for(auto && str : reg->split(str))
            {
                mrb_ary_push(mrb, arry , mrb_str_new_cstr(mrb, str.c_str()));
            }
        }
    }
    return arry ;
}

/* -------- << class CppRegexp >>-------- */
CppRegexp::~CppRegexp(void)
{
}
bool CppRegexp::match(const std::string & str)
{
    for(auto & reg : regs)
    {
        if( std::regex_search(str, reg) )
        {
            return true;
        }
    }
    return false;
}
std::list<std::string> CppRegexp::match(std::list<std::string> & text)
{
    std::list<std::string> result;
    for(auto & str : text)
    {
        if( match( str ) )
        {
            result.push_back( str );
        }
    }
    return result;
}
std::list<std::string> CppRegexp::grep(std::list<std::string> & text)
{
    std::list<std::string> result;
    if(0 < regs.size())
    {
        for(auto & str : text)
        {
            bool match = true;
            for(auto & reg : regs)
            {
                if( !std::regex_search(str, reg) )
                {
                    match = false;
                    break;
                }
            }
            if( match )
            {
                result.push_back( str );
            }
        }
    }
    return result;
}
void CppRegexp::replace(std::list<std::string> & text, const char * rep)
{
    if( rep != nullptr )
    {
        for(auto & str : text)
        {
            for(auto & reg : regs)
            {
                str = std::regex_replace(str, reg, rep);
            }
        }
    }
}
std::string CppRegexp::replace(size_t idx, const std::string & str, const char * rep)
{
    if((idx < regs.size()) && (nullptr != rep))
    {
        return std::regex_replace(str, regs[idx], rep);
    }
    return str;
}
unsigned int CppRegexp::select(const char * str)
{
    if(0 < regs.size())
    {
        unsigned int idx = 0;
        for(auto & reg : regs)
        {
            if( std::regex_search(str, reg) )
            {
                break;
            }
            idx ++;
        }
        return idx;
    }
    return 1;
}
std::list<std::string> CppRegexp::split(std::string & src)
{
    std::list<std::string> result;
    result.push_back(src);
    for(auto & reg : regs)
    {
        std::list<std::string> temp;
        for(auto str : result)
        {
            for(auto & item : str_split(str, reg))
            {
                temp.push_back(item);
            }
        }
        result.clear();
        result = temp;
    }
    return result;
}

void embkit_init_regexp(mrb_state * mrb)
{
    /* Class CppRegexp */
    struct RClass * cppregexp_class = mrb_define_class(mrb, "CppRegexp", mrb->object_class);
    MRB_SET_INSTANCE_TT(cppregexp_class, MRB_TT_CDATA);
    mrb_define_module_function(mrb, cppregexp_class, "reg_match",   mrb_guard<mrb_cppregexp_reg_match>,   MRB_ARGS_ANY());
    mrb_define_module_function(mrb, cppregexp_class, "reg_grep",    mrb_guard<mrb_cppregexp_reg_grep>,    MRB_ARGS_ANY());
    mrb_define_module_function(mrb, cppregexp_class, "reg_replace", mrb_guard<mrb_cppregexp_reg_replace>, MRB_ARGS_ANY());
    mrb_define_module_function(mrb, cppregexp_class, "reg_split",   mrb_guard<mrb_cppregexp_reg_split>,   MRB_ARGS_ANY());
    mrb_define_module_function(mrb, cppregexp_class, "reg_select",  mrb_guard<mrb_cppregexp_reg_select>,  MRB_ARGS_ANY());
    mrb_define_method( mrb, cppregexp_class, "initialize", mrb_guard<mrb_cppregexp_initialize>, MRB_ARGS_ANY()     );
    mrb_define_method( mrb, cppregexp_class, "length",     mrb_guard<mrb_cppregexp_length>,     MRB_ARGS_NONE()    );
    mrb_define_method( mrb, cppregexp_class, "match",      mrb_guard<mrb_cppregexp_match>,      MRB_ARGS_ANY()     );
    mrb_define_method( mrb, cppregexp_class, "grep",       mrb_guard<mrb_cppregexp_grep>,       MRB_ARGS_ANY()     );
    mrb_define_method( mrb, cppregexp_class, "replace",    mrb_guard<mrb_cppregexp_replace>,    MRB_ARGS_ANY()     );
    mrb_define_method( mrb, cppregexp_class, "select",     mrb_guard<mrb_cppregexp_select>,     MRB_ARGS_ANY()     );
    mrb_define_method( mrb, cppregexp_class, "split",      mrb_guard<mrb_cppregexp_split>,      MRB_ARGS_ANY()     );
}
