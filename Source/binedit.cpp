/**
 * embkit (smon)
 *
 * @file    binedit.cpp
 * @brief   BinEdit class (BinaryControl)
 * @author  Shouji, Igarashi
 *
 * (c) 2018 Shouji, Igarashi.
 */

#include "embkit.hpp"

static mrb_value mrb_bedit_initialize(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_length(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_resize(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_dump(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_write(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_memset(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_memcpy(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_memcmp(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_get(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_set(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_pos(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_crc32(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_crc16(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_crc8(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_sum(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_xsum(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_compress(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_uncompress(mrb_state * mrb, mrb_value self);
static mrb_value mrb_bedit_save(mrb_state * mrb, mrb_value self);

mrb_value Application::bedit_init(mrb_state * mrb, mrb_value self)
{
    std::lock_guard<std::mutex> lock(mtx_init);
    BinaryControl * bedit = nullptr;
    mrb_int argc; mrb_value * argv;
    mrb_get_args(mrb, "*", &argv, &argc);
    mrb_value item;
    std::list<BinaryControl *> list_bin;
    std::list<BinaryControl *> list_temp;
    switch(argc)
    {
    case 1:
        switch( mrb_type( argv[0] ) )
        {
        case MRB_TT_INTEGER:
            bedit = new BinaryControl( static_cast<int>( mrb_integer( argv[0] ) ) );
            break;
        case MRB_TT_STRING:
            {
                std::string data(RSTR_PTR(mrb_str_ptr(argv[0])));
                bedit = new BinaryControl( data );
            }
            break;
        case MRB_TT_CDATA:
            {
                BinaryControl * bin_src = get_bedit_ptr( argv[0] );
                if(nullptr != bin_src) { bedit = new BinaryControl( *bin_src ); }
            }
            break;
        case MRB_TT_ARRAY:
            while( !mrb_nil_p( item = mrb_ary_shift(mrb, argv[0])) )
            {
                switch(mrb_type(item))
                {
                case MRB_TT_STRING:
                    {
                        std::string data(RSTR_PTR(mrb_str_ptr(item)));
                        auto bin = new BinaryControl(data);
                        list_bin.push_back( bin );
                        list_temp.push_back( bin );
                    }
                    break;
                case MRB_TT_CDATA:
                    {
                        BinaryControl * bin = get_bedit_ptr(item);
                        list_bin.push_back( bin );
                    }
                    break;
                default:
                    break;
                }
            }
            bedit = new BinaryControl(list_bin);
            for(auto & bin: list_temp) { delete bin; }
            list_temp.clear();
            break;
        default:
            break;
        }
        break;
    case 2:
        if(  (MRB_TT_CDATA  == mrb_type(argv[0]))      // BinEdit object
           &&(MRB_TT_INTEGER == mrb_type(argv[1])))     // copy size
        {
            BinaryControl * bin_src = get_bedit_ptr( argv[0] );
            if(nullptr != bin_src)
            {
                bedit = new BinaryControl();
                bedit->clone(0, mrb_integer(argv[1]), *bin_src);
            }
        }
        else if(  (MRB_TT_INTEGER == mrb_type(argv[0]))     // length
                &&(MRB_TT_INTEGER == mrb_type(argv[1])))    // fill data
        {
            auto len  = static_cast<int>(mrb_integer(argv[0]));
            auto data = mrb_integer(argv[1]);
            bedit = new BinaryControl(len, data);
        }
        else
        {
        }
        break;
    case 3:
        if(  (MRB_TT_CDATA  == mrb_type(argv[0]))      // BinEdit Object
           &&(MRB_TT_INTEGER == mrb_type(argv[1]))      // copy start addresss
           &&(MRB_TT_INTEGER == mrb_type(argv[2])))     // copy size
        {
            BinaryControl * bin_src = get_bedit_ptr( argv[0] );
            if(nullptr != bin_src)
            {
                bedit = new BinaryControl();
                bedit->clone(mrb_integer(argv[1]), mrb_integer(argv[2]), *bin_src);
            }
        }
        break;
    default:
        break;
    }
    if(nullptr == bedit) { bedit = new BinaryControl(); }
    mrb_data_init(self, bedit, &mrb_bedit_context_type);
    push(bedit);
    return self;
}

mrb_value mrb_bedit_initialize(mrb_state * mrb, mrb_value self)
{
    Application * obj = Application::getObject(mrb);
    if(nullptr != obj)
    {
        auto result = obj->bedit_init(mrb, self);
        return result;
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_length(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit) { return mrb_int_value(mrb, bedit->size()); }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_resize(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        if((1 == argc) && (MRB_TT_INTEGER == mrb_type(argv[0])))
        {
            auto size = mrb_integer(argv[0]);
            auto result = bedit->resize(size);
            return mrb_int_value(mrb, result);
        }
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_dump(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int address = 0;
        mrb_int size    = bedit->size();
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if( MRB_TT_INTEGER == mrb_type(argv[0]) )
            {
                size = mrb_integer(argv[0]);
            }
            break;
        case 2:
            if(   (MRB_TT_INTEGER == mrb_type(argv[0]))     // arg 1: address
               && (MRB_TT_INTEGER == mrb_type(argv[0])) )   // arg 2: size
            {
                address = mrb_integer(argv[0]);
                size    = mrb_integer(argv[1]);
            }
            break;
        default:
            break;
        }
        if(0 < size)
        {
            std::string output;
            if( 0 < bedit->dump(address, size, output) )
            {
                return mrb_str_new_cstr(mrb, output.c_str());
            }
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_write(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int address = 0;
        mrb_int size = 0;
        char * data_ptr = nullptr;
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if(MRB_TT_STRING == mrb_type(argv[0]))
            {
                data_ptr = RSTR_PTR( mrb_str_ptr(argv[0]) );
            }
            break;
        case 2:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))
               &&(MRB_TT_STRING  == mrb_type(argv[1])))
            {
                address = mrb_integer(argv[0]);
                data_ptr = RSTR_PTR( mrb_str_ptr(argv[1]) );
            }
            else if(  (MRB_TT_STRING  == mrb_type(argv[0]))
                    &&(MRB_TT_INTEGER == mrb_type(argv[1])))
            {
                data_ptr = RSTR_PTR( mrb_str_ptr(argv[0]) );
                size     = mrb_integer(argv[1]);
            }
            else { }
            break;
        case 3:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))
               &&(MRB_TT_STRING  == mrb_type(argv[1]))
               &&(MRB_TT_INTEGER == mrb_type(argv[2])))
            {
                address  = mrb_integer(argv[0]);
                data_ptr = RSTR_PTR(mrb_str_ptr(argv[1]));
                size     = mrb_integer(argv[2]);
            }
            break;
        default:
            break;
        }
        if(nullptr != data_ptr)
        {
            std::string data(data_ptr);
            if(0 == size)
            {
                size = data.size() / 2;
            }
            auto wsize = bedit->write(address, data, size);
            return mrb_int_value(mrb, wsize);
        }
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_memset(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int size = 0;
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if(MRB_TT_INTEGER == mrb_type(argv[0]))         // arg 1: set data
            {
                size = bedit->memset(0, mrb_integer(argv[0]), bedit->size());
                break;
            }
        case 2:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: set data
               &&(MRB_TT_INTEGER == mrb_type(argv[1])))     // arg 2: set size
            {
                size = bedit->memset(0, mrb_integer(argv[0]), mrb_integer(argv[1]));
                break;
            }
        case 3:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: set start address
               &&(MRB_TT_INTEGER == mrb_type(argv[1]))      // arg 2: set data
               &&(MRB_TT_INTEGER == mrb_type(argv[2])))     // arg 3: set size
            {
                size = bedit->memset(mrb_integer(argv[0]), mrb_integer(argv[1]), mrb_integer(argv[2]));
                break;
            }
        default:
            break;
        }
        return mrb_int_value(mrb, size);
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_memcpy(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if(MRB_TT_CDATA == mrb_type(argv[0]))          // arg 1: Source BinEdit
            {
                BinaryControl * src = get_bedit_ptr(argv[0]);
                if(nullptr != src)
                {
                    auto size = src->size();
                    return mrb_int_value(mrb, bedit->memcpy(0, 0, *src, size));
                }
            }
            break;
        case 2:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dst start address
               &&(MRB_TT_CDATA  == mrb_type(argv[1])))     // arg 2: Source BinEdit
            {
                BinaryControl * src = get_bedit_ptr(argv[1]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto size     = src->size();
                    return mrb_int_value(mrb, bedit->memcpy(dst_addr, 0, *src, size));
                }
            }
            else if(  (MRB_TT_CDATA  == mrb_type(argv[0]))      // arg 1: Source BinEdit
                    &&(MRB_TT_INTEGER == mrb_type(argv[1])))     // arg 2: copy size
            {
                BinaryControl * src = get_bedit_ptr(argv[0]);
                if(nullptr != src)
                {
                    auto size = mrb_integer(argv[1]);
                    return mrb_int_value(mrb, bedit->memcpy(0, 0, *src, size));
                }
            } else { }
            break;
        case 3:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dst start address
               &&(MRB_TT_CDATA  == mrb_type(argv[1]))      // arg 2: Source BinEdit
               &&(MRB_TT_INTEGER == mrb_type(argv[2])))     // arg 3: copy size
            {
                BinaryControl * src = get_bedit_ptr(argv[1]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto size     = mrb_integer(argv[2]);
                    return mrb_int_value(mrb, bedit->memcpy(dst_addr, 0, *src, size));
                }
            }
            else if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dst start address
                    &&(MRB_TT_INTEGER == mrb_type(argv[1]))      // arg 2: source binary start address
                    &&(MRB_TT_CDATA  == mrb_type(argv[2])))     // arg 3: Source BinEdit
            {
                BinaryControl * src = get_bedit_ptr(argv[2]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto src_addr = mrb_integer(argv[1]);
                    auto size     = src->size();
                    return mrb_int_value(mrb, bedit->memcpy(dst_addr, src_addr, *src, size));
                }
            } else {}
            break;
        case 4:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dest binary start address
               &&(MRB_TT_INTEGER == mrb_type(argv[1]))      // arg 2: source binary start address
               &&(MRB_TT_CDATA  == mrb_type(argv[2]))      // arg 3: Source BinEdit
               &&(MRB_TT_INTEGER == mrb_type(argv[3])))     // arg 4: copy size
            {
                BinaryControl * src = get_bedit_ptr(argv[2]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto src_addr = mrb_integer(argv[1]);
                    auto size     = mrb_integer(argv[3]);
                    return mrb_int_value(mrb, bedit->memcpy(dst_addr, src_addr, *src, size));
                }
            }
            break;
        default:
            break;
        }
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_memcmp(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if(MRB_TT_CDATA == mrb_type(argv[0]))
            {
                BinaryControl * src = get_bedit_ptr(argv[0]);
                if(nullptr != src)
                {
                    auto size = src->size();
                    return mrb_int_value(mrb, bedit->memcmp(0, 0, *src, size));
                }
            }
            break;
        case 2:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dst start address
               &&(MRB_TT_CDATA  == mrb_type(argv[1])))     // arg 2: Source BinEdit
            {
                BinaryControl * src = get_bedit_ptr(argv[1]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto size     = src->size();
                    return mrb_int_value(mrb, bedit->memcmp(dst_addr, 0, *src, size));
                }
            }
            else if(  (MRB_TT_CDATA  == mrb_type(argv[0]))      // arg 1: Source BinEdit
                    &&(MRB_TT_INTEGER == mrb_type(argv[1])))     // arg 2: memcmp size
            {
                BinaryControl * src = get_bedit_ptr(argv[0]);
                if(nullptr != src)
                {
                    auto size = mrb_integer(argv[1]);
                    return mrb_int_value(mrb, bedit->memcmp(0, 0, *src, size));
                }
            } else { }
            break;
        case 3:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dst start address
               &&(MRB_TT_CDATA  == mrb_type(argv[1]))      // arg 2: Source BinEdit
               &&(MRB_TT_INTEGER == mrb_type(argv[2])))     // arg 3: copy size
            {
                BinaryControl * src = get_bedit_ptr(argv[1]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto src_addr = 0;
                    auto size     = mrb_integer(argv[2]);
                    return mrb_int_value(mrb, bedit->memcmp(dst_addr, src_addr, *src, size));
                }
            }
            else if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dst start address
                    &&(MRB_TT_INTEGER == mrb_type(argv[1]))      // arg 2: source binary start address
                    &&(MRB_TT_CDATA  == mrb_type(argv[2])))     // arg 3: Source BinEdit
            {
                BinaryControl * src = get_bedit_ptr(argv[2]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto src_addr = mrb_integer(argv[1]);
                    auto size     = src->size();
                    return mrb_int_value(mrb, bedit->memcmp(dst_addr, src_addr, *src, size));
                }
            } else {}
            break;
        case 4:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))      // arg 1: dest binary start address
               &&(MRB_TT_INTEGER == mrb_type(argv[1]))      // arg 2: source binary start address
               &&(MRB_TT_CDATA  == mrb_type(argv[2]))      // arg 3: Source BinEdit
               &&(MRB_TT_INTEGER == mrb_type(argv[3])))     // arg 4: copy size
            {
                BinaryControl * src = get_bedit_ptr(argv[2]);
                if(nullptr != src)
                {
                    auto dst_addr = mrb_integer(argv[0]);
                    auto src_addr = mrb_integer(argv[1]);
                    auto size     = mrb_integer(argv[3]);
                    return mrb_int_value(mrb, bedit->memcmp(dst_addr, src_addr, *src, size));
                }
            }
            break;
        default:
            break;
        }
    }
    return mrb_int_value(mrb, -2);
}
mrb_value mrb_bedit_get(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int address = bedit->get_pos();
        char *  fmt_ptr = nullptr;
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 1:
            if( MRB_TT_STRING == mrb_type(argv[0]) ) { fmt_ptr = RSTR_PTR(mrb_str_ptr(argv[0])); }  // arg 1: format
            break;
        case 2:
            if(   (MRB_TT_INTEGER == mrb_type(argv[0]))     // arg 1: address
               && (MRB_TT_STRING == mrb_type(argv[1])) )    // arg 2: format
            {
                address = mrb_integer(argv[0]);
                fmt_ptr = RSTR_PTR(mrb_str_ptr(argv[1]));
            }
            break;
        default:
            break;
        }
        if(nullptr != fmt_ptr)
        {
            std::string fmt(fmt_ptr);
            mrb_value arry = mrb_ary_new(mrb);
            if( bedit->get(mrb, address, fmt, arry) )
            {
                struct RArray *rarry = mrb_ary_ptr(arry);
                mrb_int len = ARY_LEN(rarry);
                switch(len)
                {
                case 0:
                    break;
                case 1:
                    return mrb_ary_shift(mrb, arry);
                    break;
                default:
                    return arry;
                }
            }
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_set(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int address = bedit->get_pos();
        char *  fmt_ptr = nullptr;
        mrb_value arry;
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        switch(argc)
        {
        case 2:
            if(  (MRB_TT_STRING == mrb_type(argv[0]))
               &&(MRB_TT_ARRAY  == mrb_type(argv[1])))
            {
                fmt_ptr = RSTR_PTR(mrb_str_ptr(argv[0]));
                arry = argv[1];
            }
            break;
        case 3:
            if(  (MRB_TT_INTEGER == mrb_type(argv[0]))
               &&(MRB_TT_STRING  == mrb_type(argv[1]))
               &&(MRB_TT_ARRAY   == mrb_type(argv[2])))
            {
                address = mrb_integer(argv[0]);
                fmt_ptr = RSTR_PTR(mrb_str_ptr(argv[1]));
                arry = argv[2];
            }
            break;
        default:
            break;
        }
        if(nullptr!=fmt_ptr)
        {
            std::string fmt(fmt_ptr);
            return mrb_int_value(mrb, bedit->set(mrb, address, fmt, arry));
        }
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_pos(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        if((1 == argc) && (MRB_TT_INTEGER == mrb_type(argv[0])))
        {
            bedit->set_pos(mrb_integer(argv[0]));
        }
        return mrb_int_value(mrb, bedit->ref_pos());
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_crc32(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        char temp[9] = { 0 };
        sprintf(temp, "%08X", bedit->crc32());
        return mrb_str_new_cstr(mrb, temp);
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_crc16(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        char temp[5] = { 0 };
        sprintf(temp, "%04X", bedit->modbus_crc16());
        return mrb_str_new_cstr(mrb, temp);
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_crc8(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        char temp[3] = { 0 };
        sprintf(temp, "%02X", bedit->crc8());
        return mrb_str_new_cstr(mrb, temp);
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_sum(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        char temp[3] = { 0 };
        sprintf(temp, "%02X", bedit->sum());
        return mrb_str_new_cstr(mrb, temp);
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_xsum(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        char temp[3] = { 0 };
        sprintf(temp, "%02X", bedit->xsum());
        return mrb_str_new_cstr(mrb, temp);
    }
    return mrb_nil_value();
}
mrb_value mrb_bedit_compress(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        auto size = bedit->compress();
        return mrb_int_value(mrb, size);
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_uncompress(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        auto size = bedit->uncompress();
        return mrb_int_value(mrb, size);
    }
    return mrb_int_value(mrb, 0);
}
mrb_value mrb_bedit_save(mrb_state * mrb, mrb_value self)
{
    BinaryControl * bedit = static_cast<BinaryControl *>(DATA_PTR(self));
    if(nullptr != bedit)
    {
        mrb_int argc; mrb_value * argv; mrb_get_args(mrb, "*", &argv, &argc);
        if( (1==argc) && (MRB_TT_STRING == mrb_type(argv[0])) )
        {
            std::string fname( RSTR_PTR( mrb_str_ptr( argv[0] ) ) );
            bedit->saveBinaryFile(fname);
        }
    }
    return self;
}

BinaryControl * get_bedit_ptr(mrb_value & argv)
{
    if(!mrb_data_p(argv)) { return nullptr; }      /* Integer, nil, ...: not a BinEdit */
    const mrb_data_type * src_type = DATA_TYPE(argv);
    if( src_type == &mrb_bedit_context_type )
    {
        BinaryControl * bin_src = static_cast<BinaryControl *>(DATA_PTR(argv));
        return bin_src;
    }
    return nullptr;
}


/* -------- << class BinaryControl >>-------- */
BinaryControl::~BinaryControl(void)
{
    if(nullptr!=data)
    {
        std::free(data);
    }
    length = compress_size = pos = 0;
    data = nullptr;
}

void BinaryControl::chg_compress(void)
{
    if(0 == compress_size)
    {
        compress_size = length;
        length = 0;
    }
}

void BinaryControl::alloc(size_t size)
{
    length        = size;
    compress_size = 0;
    pos           = 0;
    if( nullptr != data ) { std::free(data); data = nullptr;                        }
    if( 0 < size )        { data = static_cast<unsigned char *>(std::calloc(size, 1)); }
}

size_t BinaryControl::resize(size_t size)
{
    if(length < size)
    {
        auto temp = std::realloc(data, size);
        if(nullptr == temp) { return length; }
        data = static_cast<unsigned char *>(temp);
        std::memset(&(data[length]), 0, size - length);     /* new area is zero */
    }
    this->length = size;
    return this->length;
}

void BinaryControl::clone(mrb_int address, mrb_int size, const BinaryControl & src)
{
    if(nullptr != data) { std::free(data); data = nullptr; }
    if(0 == src.compress_size) { length = size; compress_size = 0;    }
    else                       { length = size; compress_size = size; }
    if(src.size() < size) { size = src.size(); }
    data = static_cast<unsigned char *>(std::malloc(size));
    std::memcpy(data, &(src.data[address]), size);
    pos = 0;
}

size_t BinaryControl::loadBinaryFile(std::string & fname)
{
    std::filesystem::path path(fname);
    auto            file_sz = std::filesystem::file_size(path);
    unsigned char * temp    = static_cast<unsigned char *>(std::malloc(file_sz));
    if((0 < file_sz) && (nullptr != temp))
    {
        if(std::filesystem::exists(fname))
        {
            std::ifstream fin(fname, std::ios::binary);
            if(fin.is_open())
            {
                unsigned char * org_data = data;
                fin.read(reinterpret_cast<char *>(temp), file_sz);
                {
                    data          = temp;
                    length        = file_sz;
                    compress_size = 0;
                }
                if(nullptr != org_data) { std::free(org_data); }
                pos = 0;
                return length;
            }
        }
    }
    return 0;
}

void BinaryControl::saveBinaryFile(std::string & fname)
{
    std::ofstream fout(fname, std::ios::binary);
    fout.write(reinterpret_cast<char *>(data), size());
}

uint32_t BinaryControl::compress(void)
{
    if(nullptr != data)
    {
        if(0 == compress_size)
        {
            auto size_max = LZ4_compressBound(length);
            auto cmp_data = std::malloc(size_max);
            if(nullptr != cmp_data)
            {
                compress_size = LZ4_compress_default(reinterpret_cast<const char *>(data), static_cast<char *>(cmp_data), length, size_max);
                if(compress_size < length)
                {
                    std::free(data);
                    data = static_cast<unsigned char *>(cmp_data);
                    pos = 0;
                    return compress_size;
                }
                std::free(cmp_data);
                compress_size = 0;
            }
        }
    }
    return 0;
}

uint32_t BinaryControl::uncompress(void)
{
    if(nullptr != data)
    {
        if(0 < compress_size)
        {
            if(0 < length)
            {
                auto dst = std::malloc(length);
                if(nullptr != dst)
                {
                    auto size = LZ4_decompress_safe(reinterpret_cast<const char *>(data), reinterpret_cast<char *>(dst), compress_size, length);
                    if(0 < size)
                    {
                        std::free(data);
                        data = static_cast<unsigned char *>(dst);
                        compress_size = 0;
                        length = size;
                        pos = 0;
                        return size;
                    }
                    std::free(dst);
                }
            }
            else
            {
                size_t buff_sz = 256;
                char * buff = static_cast<char *>(std::malloc(buff_sz));
                LZ4_streamDecode_t lz4s = { { 0 } };
                for(auto cnt=0; cnt < 32; cnt ++)
                {
                    auto sz = LZ4_decompress_safe(reinterpret_cast<const char *>(data), buff, compress_size, buff_sz);
                    if(0 < sz)
                    {
                        length = sz;
                        compress_size = 0;
                        std::free(data);
                        data = reinterpret_cast<unsigned char *>(buff);
                        break;
                    }
                    buff_sz <<= 1;
                    auto temp = std::realloc(buff, buff_sz);
                    if(nullptr == temp) { break; }
                    buff = static_cast<char *>(temp);
                }
            }
        }
    }
    return 0;
}

uint32_t BinaryControl::memset(mrb_int address, mrb_int set_data, mrb_int sz)
{
    uint32_t len = 0;
    auto size = this->size();
    if(address < size)
    {
        len = size - address;
        if(sz < len) { len = sz; }
        std::memset(&(data[address]), static_cast<uint8_t>(set_data), len);
    }
    return len;
}

uint32_t BinaryControl::memcpy(mrb_int address_dst, mrb_int address_src, BinaryControl & src, mrb_int len)
{
    auto dst_len = size()     - address_dst;
    auto src_len = src.size() - address_src;
    if(dst_len < len) { len = dst_len; }
    if(src_len < len) { len = src_len; }
    if(0 < len)
    {
        std::memcpy(&(data[address_dst]), &(src.data[address_src]), len);
    }
    return len;
}

int32_t BinaryControl::memcmp(mrb_int address_dst, mrb_int address_src, BinaryControl & src, mrb_int len)
{
    auto dst_len = size()     - address_dst;
    auto src_len = src.size() - address_src;
    if(dst_len < len) { len = dst_len; }
    if(src_len < len) { len = src_len; }
    if(0 < len)
    {
        return std::memcmp(&(data[address_dst]), &(src.data[address_src]), len);
    }
    return -2;
}

uint32_t BinaryControl::write(mrb_int address, std::string & data, mrb_int size)
{
    auto wlen = 0;
    std::vector<unsigned char> bin(data.size()/2);
    const unsigned char * str = reinterpret_cast<const unsigned char *>(data.c_str());
    unsigned char tmp = 0xff;
    for(auto idx=0; idx<data.size(); idx++)
    {
        if(0xff == tmp) { tmp = toValue(str[idx]); }
        else
        {
            auto v = toValue(str[idx]);
            if(0xff != v)
            {
                tmp = (tmp << 4) | v;
                bin[wlen++] = tmp;
                tmp = 0xff;
            }
        }
    }
    if(0 == size)        { size = wlen; }
    else if(wlen < size) { size = wlen; }
    else { }
    if(this->size() < (address+size)) { this->resize(address+size); }
    std::memcpy(&(this->data[address]), &(bin[0]), size);
    return size;
}

uint32_t BinaryControl::write_big(mrb_int address, std::string & data, mrb_int size)
{
    auto wlen = 0;
    std::vector<unsigned char> bin(data.size()/2);
    const unsigned char * str = reinterpret_cast<const unsigned char *>(data.c_str());
    unsigned char tmp = 0xff;
    for(auto idx=0; idx<data.size(); idx++)
    {
        if(0xff == tmp) { tmp = toValue(str[idx]); }
        else
        {
            auto v = toValue(str[idx]);
            if(0xff != v)
            {
                tmp = (tmp << 4) | v;
                bin[wlen++] = tmp;
                tmp = 0xff;
            }
        }
    }
    if(0 == size)        { size = wlen; }
    else if(wlen < size) { size = wlen; }
    else { }
    if(this->size() < (address+size)) { this->resize(address+size); }
    for(size_t idx = 0, top = size - 1; idx < size; idx ++)
    {
        this->data[address + (top - idx)] = bin[idx];
    }
    return size;
}

uint32_t BinaryControl::dump(mrb_int address, mrb_int size, std::string & output)
{
    uint32_t cnt = 0;
    auto length = this->size();
    if(address < length)
    {
        length -= address;
        if(length < size) { size = length; }
        if(0 < size)
        {
            for( ; (cnt < size); cnt ++)
            {
                char temp[4] = { 0 };
                sprintf(temp, "%02X", data[address + cnt]);
                output += temp;
            }
        }
    }
    return cnt;
}

uint32_t BinaryControl::dump_big(mrb_int address, mrb_int size, std::string & output)
{
    uint32_t cnt = 0;
    auto length = this->size();
    if(address < length)
    {
        length -= address;
        if(length < size) { size = length; }
        if(0 < size)
        {
            auto top = size - 1;
            for( ; (cnt < size); cnt ++)
            {
                char temp[4] = { 0 };
                sprintf(temp, "%02X", data[address + (top - cnt)]);
                output += temp;
            }
        }
    }
    return cnt;
}

bool BinaryControl::get(mrb_state * mrb, uint32_t address, std::string & format_, mrb_value & array)
{
    auto state = ' ';
    std::string num;
    auto format = format_ + ' ';
    auto act_c = [&]()
    {
        Byte temp;
        temp.buff[0] = data[address];
        mrb_ary_push(mrb, array, mrb_int_value(mrb, temp.val));
        address += 1;
    };
    auto act_b = [&]()
    {
        Byte temp;
        temp.buff[0] = data[address];
        mrb_ary_push(mrb, array, mrb_int_value(mrb, temp.data));
        address += 1;
    };
    auto act_s = [&]()
    {
        Word temp;
        std::memcpy(&(temp.buff[0]), &(data[address]), 2);
        mrb_ary_push(mrb, array, mrb_int_value(mrb, temp.int16));
        address += 2;
    };
    auto act_w = [&]()
    {
        Word temp;
        std::memcpy(&(temp.buff[0]), &(data[address]), 2);
        mrb_ary_push(mrb, array, mrb_int_value(mrb, temp.uint16));
        address += 2;
    };
    auto act_i = [&]()
    {
        DWord temp;
        std::memcpy(&(temp.buff[0]), &(data[address]), 4);
        mrb_ary_push(mrb, array, mrb_int_value(mrb, static_cast<int32_t>(temp.uint32)));
        address += 4;
    };
    auto act_d = [&]()
    {
        DWord temp;
        std::memcpy(&(temp.buff[0]), &(data[address]), 4);
        mrb_ary_push(mrb, array, mrb_int_value(mrb, static_cast<uint32_t>(temp.uint32)));
        address += 4;
    };
    auto act_f = [&]()
    {
        DWord temp;
        std::memcpy(&(temp.buff[0]), &(data[address]), 4);
        mrb_ary_push(mrb, array, mrb_float_value(mrb, temp.value));
        address += 4;
    };
    auto act_S = [&]()
    {
        Word temp;
        for(auto idx = 0; idx < 2; idx ++)
        {
            temp.buff[idx] = data[address + (1-idx)];
        }
        mrb_ary_push(mrb, array, mrb_int_value(mrb, temp.int16));
        address += 2;
    };
    auto act_W = [&]()
    {
        Word temp;
        for(auto idx = 0; idx < 2; idx ++)
        {
            temp.buff[idx] = data[address + (1-idx)];
        }
        mrb_ary_push(mrb, array, mrb_int_value(mrb, temp.uint16));
        address += 2;
    };
    auto act_I = [&]()
    {
        DWord temp;
        for(auto idx = 0; idx < 4; idx ++)
        {
            temp.buff[idx] = data[address + (3-idx)];
        }
        mrb_ary_push(mrb, array, mrb_int_value(mrb, static_cast<int32_t>(temp.uint32)));
        address += 4;
    };
    auto act_D = [&]()
    {
        DWord temp;
        for(auto idx = 0; idx < 4; idx ++)
        {
            temp.buff[idx] = data[address + (3-idx)];
        }
        mrb_ary_push(mrb, array, mrb_int_value(mrb, static_cast<uint32_t>(temp.uint32)));
        address += 4;
    };
    auto act_F = [&]()
    {
        DWord temp;
        for(auto idx = 0; idx < 4; idx ++)
        {
            temp.buff[idx] = data[address + (3-idx)];
        }
        mrb_ary_push(mrb, array, mrb_float_value(mrb, temp.value));
        address += 4;
    };
    std::map<char, std::function<void()>> act2 =
    {
        {'c', act_c},
        {'b', act_b},
        {'s', act_s}, {'S', act_S},
        {'w', act_w}, {'W', act_W},
        {'i', act_i}, {'I', act_I},
        {'d', act_d}, {'D', act_D},
        {'f', act_f}, {'F', act_F},
    };
    auto act_a = [&]()
    {
        size_t size = stoi(num);
        if(this->size() < (address + size))
        {
            if(address < this->size()) { size = this->size() - address; }
            else { size = 0; }
        }
        char str[size + 1];
        str[size] = '\0';
        std::memcpy(str, &(data[address]), size);
        mrb_ary_push(mrb, array, mrb_str_new_cstr(mrb, str));
        address += size;
    };
    auto act_A = [&]()
    {
        size_t size = stoi(num);
        if(this->size() < (address + size))
        {
            if(address < this->size()) { size = this->size() - address; }
            else { size = 0; }
        }
        char str[size + 1];
        str[size] = '\0';
        for(size_t idx = 0, top = size - 1; idx < size; idx ++)
        {
            str[top - idx] = data[address + idx];
        }
        mrb_ary_push(mrb, array, mrb_str_new_cstr(mrb, str));
        address += size;
    };
    auto act_h = [&]()
    {
        mrb_int addr = address;
        mrb_int size = static_cast<unsigned int>(stoi(num));
        std::string hex;
        dump(addr, size, hex);
        mrb_ary_push(mrb, array, mrb_str_new_cstr(mrb, hex.c_str()));
        address += size;
    };
    auto act_H = [&]()
    {
        mrb_int addr = address;
        mrb_int size = static_cast<unsigned int>(stoi(num));
        std::string hex;
        dump_big(addr, size, hex);
        mrb_ary_push(mrb, array, mrb_str_new_cstr(mrb, hex.c_str()));
        address += size;
    };
    std::map<char, std::function<void()>> act =
    {
        {'a', act_a}, {'A', act_A},
        {'h', act_h}, {'H', act_H}
    };
    for(auto ch: format)
    {
        if(('0' <= ch) && (ch <= '9'))
        {
            num += ch;
        }
        else
        {
            if(0 < act.count(state)) { (act[state])(); }
            else { }
            num.clear();
            state = ' ';
            if(0 < act2.count(ch))    { (act2[ch])(); }
            else
            {
                static const char check[] = "aAhH";
                if(nullptr != strchr(check, ch)) { state = ch; }
                else { }
            }
        }
    }
    pos = address;
    return true;
}

mrb_int BinaryControl::set(mrb_state * mrb, uint32_t address, std::string & format_, mrb_value & array)
{
    mrb_int size = 0;
    auto act_c = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.val = static_cast<int8_t>(mrb_integer(item));                  } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.val = stoi(str); } break;
            default:             { len = 0;                                                            } break;
            }
            if(0 < len)
            {
                if(this->size() < address+1) { this->resize(address+1); }
                data[address] = temp.data;
                address += 1; size += 1;
            }
        }
    };
    auto act_b = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.data = static_cast<uint8_t>(mrb_integer(item));                 } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.data = stoi(str); } break;
            default:             { len = 0;                                                             } break;
            }
            if(0 < len)
            {
                if(this->size() < address+1) { this->resize(address+1); }
                data[address] = temp.data;
                address += 1; size += 1;
            }
        }
    };
    auto act_s = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.int16 = static_cast<int16_t>(mrb_integer(item));                  } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.uint16 = stoi(str); } break;
            default:             { len = 0;                                                               } break;
            }
            if(0 < len)
            {
                if(this->size() < address+2) { this->resize(address+2); }
                std::memcpy(&(data[address]), &(temp.buff[0]), 2);
                address += 2; size += 2;
            }
        }
    };
    auto act_w = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.uint16 = static_cast<uint16_t>(mrb_integer(item));                } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.uint16 = stoi(str); } break;
            default:             { len = 0;                                                               } break;
            }
            if(0 < len)
            {
                if(this->size() < address+2) { this->resize(address+2); }
                std::memcpy(&(data[address]), &(temp.buff[0]), 2);
                address += 2; size += 2;
            }
        }
    };
    auto act_i = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.int32 = static_cast<int32_t>(mrb_integer(item));                 } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.int32 = stoi(str); } break;
            default:             { len = 0;                                                              } break;
            }
            if(0 < len)
            {
                if(this->size() < address+4) { this->resize(address+4); }
                std::memcpy(&(data[address]), &(temp.buff[0]), 4);
                address += 4;
                size += 4;
            }
        }
    };
    auto act_d = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.uint32 = static_cast<uint32_t>(mrb_integer(item));                } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.uint32 = stoi(str); } break;
            default:             { len = 0;                                                               } break;
            }
            if(0 < len)
            {
                if(this->size() < address+4) { this->resize(address+4); }
                std::memcpy(&(data[address]), &(temp.buff[0]), 4);
                address += 4;
                size += 4;
            }
        }
    };
    auto act_f = [&]()
    {
        DWord temp = { 0 };
        auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_FLOAT:
                temp.value = static_cast<float>(mrb_float(item));
                break;
            case MRB_TT_INTEGER:
                temp.value = static_cast<float>(mrb_integer(item));
                break;
            case MRB_TT_STRING:
                temp.value  = stof(std::string(RSTR_PTR(mrb_str_ptr(item))));
                break;
            default:
                len = 0;
                break;
            }
            if(0 < len)
            {
                if(this->size() < address+4) { this->resize(address+4); }
                std::memcpy(&(data[address]), &(temp.buff[0]), 4);
                address += 4;
                size += 4;
            }
        }
    };
    auto act_S = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.int16 = static_cast<int16_t>(mrb_integer(item));                  } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.uint16 = stoi(str); } break;
            default:             { len = 0;                                                               } break;
            }
            if(0 < len)
            {
                if(this->size() < address+2) { this->resize(address+2); }
                for(auto idx = 0; idx < 2; idx ++) { data[address + (1-idx)] = temp.buff[idx]; }
                address += 2; size += 2;
            }
        }
    };
    auto act_W = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.uint16 = static_cast<uint16_t>(mrb_integer(item));                } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.uint16 = stoi(str); } break;
            default:             { len = 0;                                                               } break;
            }
            if(0 < len)
            {
                if(this->size() < address+2) { this->resize(address+2); }
                for(auto idx = 0; idx < 2; idx ++) { data[address + (1-idx)] = temp.buff[idx]; }
                address += 2; size += 2;
            }
        }
    };
    auto act_I = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.int32 = static_cast<int32_t>(mrb_integer(item));                 } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.int32 = stoi(str); } break;
            default:             { len = 0;                                                              } break;
            }
            if(0 < len)
            {
                if(this->size() < address+4) { this->resize(address+4); }
                for(auto idx=0; idx<4; idx ++) { data[address + (3-idx)] = temp.buff[idx]; }
                address += 4; size += 4;
            }
        }
    };
    auto act_D = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_INTEGER: { temp.uint32 = static_cast<uint32_t>(mrb_integer(item));                } break;
            case MRB_TT_STRING:  { std::string str(RSTR_PTR(mrb_str_ptr(item))); temp.uint32 = stoi(str); } break;
            default:             { len = 0;                                                               } break;
            }
            if(0 < len)
            {
                if(this->size() < address+4) { this->resize(address+4); }
                for(auto idx=0; idx<4; idx ++) { data[address + (3-idx)] = temp.buff[idx]; }
                address += 4; size += 4;
            }
        }
    };
    auto act_F = [&]()
    {
        DWord temp = { 0 }; auto len = 1;
        auto item = mrb_ary_shift(mrb, array);
        if(!mrb_nil_p(item))
        {
            switch(mrb_type(item))
            {
            case MRB_TT_FLOAT:
                temp.value  = static_cast<float>(mrb_float(item));
                break;
            case MRB_TT_INTEGER:
                temp.value = static_cast<float>(mrb_integer(item));
                break;
            case MRB_TT_STRING:
                temp.value  = stof(std::string(RSTR_PTR(mrb_str_ptr(item))));
                break;
                break;
            default:
                len = 0;
                break;
            }
            if(0 < len)
            {
                if(this->size() < address+4) { this->resize(address+4); }
                for(auto idx=0; idx<4; idx ++) { data[address + (3-idx)] = temp.buff[idx]; }
                address += 4; size += 4;
            }
        }
    };
    auto act_a = [&]()
    {
        auto item = mrb_ary_shift(mrb, array);
        if(MRB_TT_STRING == mrb_type(item))
        {
            char * msg = RSTR_PTR(mrb_str_ptr(item));
            size_t msg_sz = strlen(msg);
            if(this->size() < address+msg_sz) { this->resize(address+msg_sz); }
            std::memcpy(&(data[address]), msg, msg_sz);
            address += msg_sz; size += msg_sz;
        }
    };
    auto act_A = [&]()
    {
        auto item = mrb_ary_shift(mrb, array);
        if(MRB_TT_STRING == mrb_type(item))
        {
            char * msg = RSTR_PTR(mrb_str_ptr(item));
            size_t msg_sz = strlen(msg);
            if(this->size() < address+msg_sz) { this->resize(address+msg_sz); }
            for(size_t idx = 0, top = msg_sz - 1; idx < msg_sz; idx ++)
            {
                data[address + idx] = msg[top - idx];
            }
            address += msg_sz; size += msg_sz;
        }
    };
    auto act_h = [&]()
    {
        auto item = mrb_ary_shift(mrb, array);
        if(MRB_TT_STRING == mrb_type(item))
        {
            std::string data(RSTR_PTR(mrb_str_ptr(item)));
            auto sz = (data.size() / 2);
            if(this->size() < address+sz) { this->resize(address+sz); }
            auto w_size = write(address, data, (data.size() / 2));
            address += w_size; size += w_size;
        }
    };
    auto act_H = [&]()
    {
        auto item = mrb_ary_shift(mrb, array);
        if(MRB_TT_STRING == mrb_type(item))
        {
            std::string data(RSTR_PTR(mrb_str_ptr(item)));
            auto sz = (data.size() / 2);
            if(this->size() < address+sz) { this->resize(address+sz); }
            auto w_size = write_big(address, data, sz);
            address += w_size; size += w_size;
        }
    };
    std::map<std::string, std::function<void()>> act =
    {
        {"c", act_c},
        {"b", act_b},
        {"s", act_s}, {"S", act_S},
        {"w", act_w}, {"W", act_W},
        {"i", act_i}, {"I", act_I},
        {"d", act_d}, {"D", act_D},
        {"f", act_f}, {"F", act_F},
        {"a", act_a}, {"A", act_A},
        {"h", act_h}, {"H", act_H}
    };
    auto format = format_ + ' ';
    for(auto t: format)
    {
        std::string key; key += t;
        if(0 < act.count(key)) { (act[key])(); }
        else { }
    }
    pos = address;
    return size;
}

unsigned short BinaryControl::modbus_crc16(void)
{
    static const unsigned short modbusCRC[256] =
    {
        0x0000, 0xC1C0, 0x81C1, 0x4001, 0x01C3, 0xC003, 0x8002, 0x41C2, 0x01C6, 0xC006, 0x8007, 0x41C7, 0x0005, 0xC1C5, 0x81C4,
        0x4004, 0x01CC, 0xC00C, 0x800D, 0x41CD, 0x000F, 0xC1CF, 0x81CE, 0x400E, 0x000A, 0xC1CA, 0x81CB, 0x400B, 0x01C9, 0xC009,
        0x8008, 0x41C8, 0x01D8, 0xC018, 0x8019, 0x41D9, 0x001B, 0xC1DB, 0x81DA, 0x401A, 0x001E, 0xC1DE, 0x81DF, 0x401F, 0x01DD,
        0xC01D, 0x801C, 0x41DC, 0x0014, 0xC1D4, 0x81D5, 0x4015, 0x01D7, 0xC017, 0x8016, 0x41D6, 0x01D2, 0xC012, 0x8013, 0x41D3,
        0x0011, 0xC1D1, 0x81D0, 0x4010, 0x01F0, 0xC030, 0x8031, 0x41F1, 0x0033, 0xC1F3, 0x81F2, 0x4032, 0x0036, 0xC1F6, 0x81F7,
        0x4037, 0x01F5, 0xC035, 0x8034, 0x41F4, 0x003C, 0xC1FC, 0x81FD, 0x403D, 0x01FF, 0xC03F, 0x803E, 0x41FE, 0x01FA, 0xC03A,
        0x803B, 0x41FB, 0x0039, 0xC1F9, 0x81F8, 0x4038, 0x0028, 0xC1E8, 0x81E9, 0x4029, 0x01EB, 0xC02B, 0x802A, 0x41EA, 0x01EE,
        0xC02E, 0x802F, 0x41EF, 0x002D, 0xC1ED, 0x81EC, 0x402C, 0x01E4, 0xC024, 0x8025, 0x41E5, 0x0027, 0xC1E7, 0x81E6, 0x4026,
        0x0022, 0xC1E2, 0x81E3, 0x4023, 0x01E1, 0xC021, 0x8020, 0x41E0, 0x01A0, 0xC060, 0x8061, 0x41A1, 0x0063, 0xC1A3, 0x81A2,
        0x4062, 0x0066, 0xC1A6, 0x81A7, 0x4067, 0x01A5, 0xC065, 0x8064, 0x41A4, 0x006C, 0xC1AC, 0x81AD, 0x406D, 0x01AF, 0xC06F,
        0x806E, 0x41AE, 0x01AA, 0xC06A, 0x806B, 0x41AB, 0x0069, 0xC1A9, 0x81A8, 0x4068, 0x0078, 0xC1B8, 0x81B9, 0x4079, 0x01BB,
        0xC07B, 0x807A, 0x41BA, 0x01BE, 0xC07E, 0x807F, 0x41BF, 0x007D, 0xC1BD, 0x81BC, 0x407C, 0x01B4, 0xC074, 0x8075, 0x41B5,
        0x0077, 0xC1B7, 0x81B6, 0x4076, 0x0072, 0xC1B2, 0x81B3, 0x4073, 0x01B1, 0xC071, 0x8070, 0x41B0, 0x0050, 0xC190, 0x8191,
        0x4051, 0x0193, 0xC053, 0x8052, 0x4192, 0x0196, 0xC056, 0x8057, 0x4197, 0x0055, 0xC195, 0x8194, 0x4054, 0x019C, 0xC05C,
        0x805D, 0x419D, 0x005F, 0xC19F, 0x819E, 0x405E, 0x005A, 0xC19A, 0x819B, 0x405B, 0x0199, 0xC059, 0x8058, 0x4198, 0x0188,
        0xC048, 0x8049, 0x4189, 0x004B, 0xC18B, 0x818A, 0x404A, 0x004E, 0xC18E, 0x818F, 0x404F, 0x018D, 0xC04D, 0x804C, 0x418C,
        0x0044, 0xC184, 0x8185, 0x4045, 0x0187, 0xC047, 0x8046, 0x4186, 0x0182, 0xC042, 0x8043, 0x4183, 0x0041, 0xC181, 0x8180,
        0x4040
    };
    MyEntity::CalcCRC16 crc(modbusCRC);
    for(size_t idx = 0; idx < length; idx ++)
    {
        crc << data[idx];
    }
    return *crc;
}

unsigned char BinaryControl::crc8(void)
{
    static const unsigned char crctab8[16] = { 0x00,0x9B,0xAD,0x36,0xC1,0x5A,0x6C,0xF7,0x19,0x82,0xB4,0x2F,0xD8,0x43,0x75,0xEE };
    unsigned char crc = 0;
    unsigned char high = 0;
    for(unsigned int idx = 0; idx < length; idx ++)
    {
        unsigned char data = this->data[idx];
        high = crc >> 4;
        crc <<= 4;
        crc ^= crctab8[ high ^ (data >> 4) ];

        high = crc >> 4;
        crc <<= 4;
        crc ^= crctab8[ high ^ (data & 0x0f) ];
    }
    return crc;
}

uint32_t BinaryControl::crc32(void)
{
    static const uint32_t tbl_crc32[256] =
    {
        0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3, 0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988, 0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
        0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7, 0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
        0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172, 0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b, 0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
        0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f, 0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924, 0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
        0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433, 0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
        0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e, 0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457, 0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
        0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb, 0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0, 0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
        0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f, 0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
        0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a, 0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683, 0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
        0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7, 0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc, 0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
        0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b, 0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
        0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236, 0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f, 0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
        0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713, 0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38, 0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
        0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777, 0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
        0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2, 0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db, 0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
        0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf, 0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94, 0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d
    };
    uint32_t crc = 0xFFFFFFFF;
    for(unsigned int idx = 0; idx < length; idx ++)
    {
        crc = tbl_crc32[(crc ^ this->data[idx]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFF;
}

unsigned char BinaryControl::sum(void)
{
    unsigned char sum = 0;
    for(unsigned int idx = 0; idx < length; idx ++)
    {
        sum += this->data[idx];
    }
    sum = ~sum;
    sum += 1;
    return sum;
}

unsigned char BinaryControl::xsum(void)
{
    unsigned char sum = 0;
    for(unsigned int idx = 0; idx < length; idx ++)
    {
        sum ^= this->data[idx];
    }
    return sum;
}

void embkit_init_bedit(mrb_state * mrb)
{
    /* Class BinEdit */
    struct RClass * bedit_class = mrb_define_class(mrb, "BinEdit", mrb->object_class);
    MRB_SET_INSTANCE_TT(bedit_class, MRB_TT_CDATA);
    mrb_define_method( mrb, bedit_class, "initialize", mrb_guard<mrb_bedit_initialize>, MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "length",     mrb_guard<mrb_bedit_length>,     MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "resize",     mrb_guard<mrb_bedit_resize>,     MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "dump",       mrb_guard<mrb_bedit_dump>,       MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "write",      mrb_guard<mrb_bedit_write>,      MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "memset",     mrb_guard<mrb_bedit_memset>,     MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "memcpy",     mrb_guard<mrb_bedit_memcpy>,     MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "memcmp",     mrb_guard<mrb_bedit_memcmp>,     MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "get",        mrb_guard<mrb_bedit_get>,        MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "set",        mrb_guard<mrb_bedit_set>,        MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "pos",        mrb_guard<mrb_bedit_pos>,        MRB_ARGS_ANY()     );
    mrb_define_method( mrb, bedit_class, "crc32",      mrb_guard<mrb_bedit_crc32>,      MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "crc16",      mrb_guard<mrb_bedit_crc16>,      MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "crc8",       mrb_guard<mrb_bedit_crc8>,       MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "sum",        mrb_guard<mrb_bedit_sum>,        MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "xsum",       mrb_guard<mrb_bedit_xsum>,       MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "compress",   mrb_guard<mrb_bedit_compress>,   MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "uncompress", mrb_guard<mrb_bedit_uncompress>, MRB_ARGS_NONE()    );
    mrb_define_method( mrb, bedit_class, "save",       mrb_guard<mrb_bedit_save>,       MRB_ARGS_ANY()     );
}
