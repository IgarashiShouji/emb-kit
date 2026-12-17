/**
 * embkit (smon)
 *
 * @file    xlsx.cpp
 * @brief   OpenXLSX class (OpenXLSXCtrl)
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "embkit.hpp"

static mrb_value mrb_xlsx_initialize(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_create(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_open(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_worksheet(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_sheet_names(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_set_seet_name(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_set_value(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_cell(mrb_state * mrb, mrb_value self);
static mrb_value mrb_xlsx_save(mrb_state * mrb, mrb_value self);

mrb_value Application::xlsx_init(mrb_state * mrb, mrb_value self)
{
    std::lock_guard<std::mutex> lock(mtx_init);
    OpenXLSXCtrl * xlsx = new OpenXLSXCtrl();
    mrb_data_init(self, xlsx, &mrb_xlsx_context_type);
    push(xlsx);
    return self;
}

mrb_value mrb_xlsx_initialize(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->xlsx_init(mrb, self);
        return result;
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_create(mrb_state * mrb, mrb_value self)
{
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    switch(argc)
    {
    case 1:
        if( !mrb_nil_p(proc) )
        {
            OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
            if(nullptr != xlsx)
            {
                std::string fname( RSTR_PTR( mrb_str_ptr( argv[0] ) ) );
                xlsx->create(fname);
                xlsx->workbook();
                mrb_value result = mrb_yield_argv(mrb, proc, 0, nullptr);
                xlsx->save();
                xlsx->close();
                return result;
            }
        }
        break;
    default:
        break;
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_open(mrb_state * mrb, mrb_value self)
{
    mrb_value proc; mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "&*", &proc, &argv, &argc);
    if((1 == argc) && (!mrb_nil_p(proc)))
    {
        OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
        if(nullptr != xlsx)
        {
            struct RString * s = mrb_str_ptr(argv[0]);
            std::string fname(RSTR_PTR(s));
            xlsx->open(fname);
            xlsx->workbook();
            mrb_value ret = mrb_yield_argv(mrb, proc, 0, nullptr);
            xlsx->close();
            return ret;
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_worksheet(mrb_state * mrb, mrb_value self)
{
    OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
    if(nullptr != xlsx)
    {
        mrb_value proc; mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "&*", &proc, &argv, &argc);
        if((1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])) && (!mrb_nil_p(proc)))
        {
            std::string sheet_name( RSTR_PTR(mrb_str_ptr(argv[0])) );
            xlsx->worksheet(sheet_name);
            return mrb_yield_argv(mrb, proc, 0, nullptr);
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_sheet_names(mrb_state * mrb, mrb_value self)
{
    mrb_value arry = mrb_ary_new(mrb);
    OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
    if(nullptr != xlsx)
    {
        auto list = xlsx->getWorkSheetNames();
        for(auto & name: list)
        {
            mrb_ary_push(mrb, arry, mrb_str_new_cstr(mrb, name.c_str()));
        }
    }
    return arry;
}
mrb_value mrb_xlsx_set_seet_name(mrb_state * mrb, mrb_value self)
{
    OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
    if(nullptr != xlsx )
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if( (1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])) )
        {
            std::string sheet_name( RSTR_PTR(mrb_str_ptr(argv[0])) );
            xlsx->set_sheet_name(sheet_name);
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_set_value(mrb_state * mrb, mrb_value self)
{
    OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
    if(nullptr != xlsx)
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if( (2 == argc) && (MRB_TT_STRING == mrb_type(argv[0])) )
        {
            std::string cel( RSTR_PTR(mrb_str_ptr(argv[0])) );
            switch( mrb_type( argv[1] ) )
            {
            case MRB_TT_INTEGER:
                {
                    int value = static_cast<int>(mrb_integer(argv[1]));
                    xlsx->set_cell_value(cel, value);
                }
                break;
            case MRB_TT_FLOAT:
                {
                    float value = static_cast<float>(mrb_float(argv[1]));
                    xlsx->set_cell_value(cel, value);
                }
                break;
            case MRB_TT_STRING:
                {
                    struct RString * str_value = mrb_str_ptr(argv[1]);
                    char * value = RSTR_PTR(str_value);
                    xlsx->set_cell_value(cel, value);
                }
                break;
            case MRB_TT_TRUE:   xlsx->set_cell_value(cel, 1); break;
            case MRB_TT_FALSE:  xlsx->set_cell_value(cel, 0); break;
            default:
                break;
            }
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_cell(mrb_state * mrb, mrb_value self)
{
    OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
    if(nullptr != xlsx )
    {
        mrb_int argc; mrb_value * argv;
        mrb_get_args(mrb, "*", &argv, &argc);
        if( (1 == argc) && (MRB_TT_STRING == mrb_type(argv[0])) )
        {
            std::string cell_name( RSTR_PTR(mrb_str_ptr(argv[0])) );
            OpenXLSXCtrl::Data val;
            std::string str; val.str = &str;
            auto type = xlsx->get_cell(cell_name, val);
            switch(type)
            {
            case OpenXLSXCtrl::Boolean:
                return mrb_bool_value(val.vint != 0);
            case OpenXLSXCtrl::Integer:
                return mrb_int_value( mrb, val.vint );
            case OpenXLSXCtrl::Float:
                return mrb_float_value( mrb, val.vfloat );
            case OpenXLSXCtrl::String:
                return mrb_str_new_cstr( mrb, str.c_str() );
            case OpenXLSXCtrl::Empty:
            case OpenXLSXCtrl::Error:
            default:
                break;
            }
        }
        else
        {
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_xlsx_save(mrb_state * mrb, mrb_value self)
{
    OpenXLSXCtrl * xlsx = static_cast<OpenXLSXCtrl *>(DATA_PTR(self));
    if(nullptr != xlsx ) { xlsx->save(); }
    return self;
}

/* -------- << class OpenXLSXCtrl >>-------- */
OpenXLSXCtrl::~OpenXLSXCtrl(void)
{
}
void OpenXLSXCtrl::worksheet(std::string & sheet_name)
{
    auto list = book.worksheetNames();
    for(auto & name: list)
    {
        if( name == sheet_name )
        {
            sheet = book.worksheet(sheet_name);
            return;
        }
    }
    book.addWorksheet(sheet_name);
    sheet = book.worksheet(sheet_name);
}
OpenXLSXCtrl::Type OpenXLSXCtrl::get_cell(std::string & cell, OpenXLSXCtrl::Data & val) const
{
    switch( (sheet.cell(OpenXLSX::XLCellReference(cell)).value()).type() )
    {
    case OpenXLSX::XLValueType::Empty:
        return Empty;
    case OpenXLSX::XLValueType::Boolean:
        if( (sheet.cell(OpenXLSX::XLCellReference(cell)).value()).get<bool>() ) { val.vint = 1; }
        else                                                                    { val.vint = 0; }
        return Boolean;
    case OpenXLSX::XLValueType::Integer:
        val.vint = static_cast<int>((sheet.cell(OpenXLSX::XLCellReference(cell)).value()).get<int64_t>());
        return Integer;
    case OpenXLSX::XLValueType::Float:
        val.vfloat = static_cast<float>((sheet.cell(OpenXLSX::XLCellReference(cell)).value()).get<double>());
        return Float;
    case OpenXLSX::XLValueType::String:
        *(val.str) = ((sheet.cell(OpenXLSX::XLCellReference(cell)).value()).get<std::string>());
        return String;
    case OpenXLSX::XLValueType::Error:
    default:
        break;
    }
    return Error;
}


void embkit_init_xlsx(mrb_state * mrb)
{
    /* Class OpenXLSX */
    struct RClass * xlsx_class = mrb_define_class(mrb, "OpenXLSX", mrb->object_class);
    MRB_SET_INSTANCE_TT(xlsx_class, MRB_TT_CDATA);
    mrb_define_method( mrb, xlsx_class, "initialize",       mrb_guard<mrb_xlsx_initialize>,        MRB_ARGS_NONE()         );
    mrb_define_method( mrb, xlsx_class, "create",           mrb_guard<mrb_xlsx_create>,            MRB_ARGS_ANY()          );
    mrb_define_method( mrb, xlsx_class, "open",             mrb_guard<mrb_xlsx_open>,              MRB_ARGS_ANY()          );
    mrb_define_method( mrb, xlsx_class, "sheet",            mrb_guard<mrb_xlsx_worksheet>,         MRB_ARGS_ANY()          );
    mrb_define_method( mrb, xlsx_class, "sheet_names",      mrb_guard<mrb_xlsx_sheet_names>,       MRB_ARGS_NONE()         );
    mrb_define_method( mrb, xlsx_class, "setSheetName",     mrb_guard<mrb_xlsx_set_seet_name>,     MRB_ARGS_ANY()          );
    mrb_define_method( mrb, xlsx_class, "set_value",        mrb_guard<mrb_xlsx_set_value>,         MRB_ARGS_ANY()          );
    mrb_define_method( mrb, xlsx_class, "cell",             mrb_guard<mrb_xlsx_cell>,              MRB_ARGS_ANY()          );
    mrb_define_method( mrb, xlsx_class, "save",             mrb_guard<mrb_xlsx_save>,              MRB_ARGS_NONE()         );
}
