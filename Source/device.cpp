/**
 * embkit
 *
 * @file    device.cpp
 * @brief   mruby classes Gpio, I2c and Spi (Include/device.hpp), and the helpers of device.hpp
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * Gpio.open, I2c.open, Spi.open, I2c.scan and Raspi.gpio are in Source/default_options.rb.
 */

#include "embkit.hpp"
#include "device.hpp"

/* ======================================================================== helpers of device.hpp */
namespace device
{

Bytes from_hex(const std::string & hex)
{
    Bytes data;
    int high = -1;
    for(auto ch : hex)
    {
        auto v = toValue(static_cast<unsigned char>(ch));
        if(0xff == v) { continue; }
        if(high < 0) { high = v; }
        else         { data.push_back(static_cast<uint8_t>((high << 4) | v)); high = -1; }
    }
    return data;
}

std::string to_hex(const Bytes & data)
{
    static const char digits[] = "0123456789ABCDEF";
    std::string hex;
    for(auto v : data) { hex += digits[v >> 4]; hex += digits[v & 0x0f]; }
    return hex;
}

long to_number(const std::string & str)
{
    size_t idx = 0;
    long value;
    if((2 < str.size()) && ('0' == str[0]) && ('x' == std::tolower(str[1]))) { value = std::stol(str.substr(2), &idx, 16); idx += 2; }
    else if((1 < str.size()) && ('h' == std::tolower(str.back())))         { value = std::stol(str.substr(0, str.size() - 1), &idx, 16); idx += 1; }
    else                                                                   { value = std::stol(str, &idx, 10); }
    if(idx != str.size()) { throw std::invalid_argument("not a number: " + str); }
    return value;
}

namespace
{
    bool all_of(const std::string & str, const char * chars)
    {
        return (!str.empty()) && (std::string::npos == str.find_first_not_of(chars));
    }
    std::vector<std::string> split(const std::string & str, char sep)
    {
        std::vector<std::string> list;
        std::string item;
        std::istringstream in(str);
        while(std::getline(in, item, sep)) { list.push_back(item); }
        return list;
    }
    std::string to_path(const std::string & name, const char * numbers, const std::string & prefix)
    {
        if(all_of(name, numbers)) { return "/dev/" + prefix + name; }
        if(('/' == name[0]) || ('.' == name[0])) { return name; }
        return "/dev/" + name;
    }
}

std::string GpioChip::chip_path(const std::string & chip)
{
    if(chip.empty()) { return header_chip(); }
    return to_path(chip, "0123456789", "gpiochip");
}

std::string I2cBus::bus_path(const std::string & bus)
{
    if(bus.empty()) { throw std::invalid_argument("i2c: no bus"); }
    return to_path(bus, "0123456789", "i2c-");
}

void I2cBus::parse(const std::string & spec, std::string & path, int & address)
{
    auto list = split(spec, ',');
    if(list.empty()) { throw std::invalid_argument("i2c: no bus"); }
    if(2 < list.size()) { throw std::invalid_argument("i2c: BUS[,ADDRESS]: " + spec); }
    path    = bus_path(list[0]);
    address = ((2 == list.size()) ? static_cast<int>(to_number(list[1])) : -1);
}

std::string SpiDev::dev_path(const std::string & dev)
{
    if(dev.empty()) { throw std::invalid_argument("spi: no device"); }
    return to_path(dev, "0123456789.", "spidev");
}

void SpiDev::parse(const std::string & spec, std::string & path, uint32_t & speed, int & mode)
{
    auto list = split(spec, ',');
    if(list.empty()) { throw std::invalid_argument("spi: no device"); }
    path = dev_path(list[0]);
    for(size_t idx = 1; idx < list.size(); idx ++)
    {
        auto & item = list[idx];
        if((5 == item.size()) && (0 == item.rfind("mode", 0)) && ('0' <= item[4]) && (item[4] <= '3')) { mode = item[4] - '0'; continue; }
        if(!parse_speed(item, speed)) { throw std::invalid_argument("spi: DEVICE[,SPEED][,modeN]: " + spec); }
    }
}

/* 1000000, 1000k, 1M */
bool SpiDev::parse_speed(const std::string & text, uint32_t & speed)
{
    uint32_t unit = 1;
    std::string num = text;
    if(!num.empty() && (('k' == num.back()) || ('K' == num.back()))) { unit = 1000;    num.pop_back(); }
    else if(!num.empty() && ('M' == num.back()))                     { unit = 1000000; num.pop_back(); }
    if(num.empty() || (9 < num.size()) || !all_of(num, "0123456789")) { return false; }
    auto value = std::stoull(num) * unit;
    if((0 == value) || (UINT32_MAX < value)) { return false; }
    speed = static_cast<uint32_t>(value);
    return true;
}

} /* namespace device */

/* ======================================================================== mruby */
namespace
{

template<class T> void device_free(mrb_state * mrb, void * ptr) { delete static_cast<T *>(ptr); }
const struct mrb_data_type mrb_gpio_type = { "Gpio", device_free<device::GpioChip> };
const struct mrb_data_type mrb_i2c_type  = { "I2c",  device_free<device::I2cBus>   };
const struct mrb_data_type mrb_spi_type  = { "Spi",  device_free<device::SpiDev>   };

/* the C++ object (nullptr: closed, or not initialized yet) */
template<class T> T * device_ptr(mrb_value self, const mrb_data_type * type)
{
    return ((mrb_data_p(self) && (DATA_TYPE(self) == type)) ? static_cast<T *>(DATA_PTR(self)) : nullptr);
}
template<class T> T * device_of(mrb_state * mrb, mrb_value self, const mrb_data_type * type)
{
    T * ptr = device_ptr<T>(self, type);
    if(nullptr == ptr) { throw std::runtime_error(std::string(type->struct_name) + ": closed"); }
    return ptr;
}
device::GpioChip * gpio_of(mrb_state * mrb, mrb_value self) { return device_of<device::GpioChip>(mrb, self, &mrb_gpio_type); }
device::I2cBus *   i2c_of(mrb_state * mrb, mrb_value self)  { return device_of<device::I2cBus>(mrb, self, &mrb_i2c_type);    }
device::SpiDev *   spi_of(mrb_state * mrb, mrb_value self)  { return device_of<device::SpiDev>(mrb, self, &mrb_spi_type);    }

/* close: delete the C++ object now (the GC would do it later) */
template<class T> void device_close(mrb_state * mrb, mrb_value self, const mrb_data_type * type)
{
    T * ptr = device_ptr<T>(self, type);
    if(nullptr != ptr)
    {
        DATA_PTR(self) = nullptr;
        delete ptr;
    }
}

/* nil, an Integer, a String or a Symbol as a string */
std::string text_of(mrb_state * mrb, mrb_value val)
{
    switch(mrb_type(val))
    {
    case MRB_TT_FALSE:   return "";     /* nil */
    case MRB_TT_INTEGER: return std::to_string(mrb_integer(val));
    case MRB_TT_STRING:  return std::string(RSTRING_PTR(val), RSTRING_LEN(val));
    case MRB_TT_SYMBOL:  return mrb_sym_name(mrb, mrb_symbol(val));
    default:             throw std::invalid_argument("not a String: " + std::string(mrb_obj_classname(mrb, val)));
    }
}

mrb_int int_of(mrb_value val, const char * what)
{
    if(mrb_integer_p(val)) { return mrb_integer(val); }
    throw std::invalid_argument(std::string(what) + " is not an Integer");
}

/* data to send: hex String, BinEdit, Array of Integer, or an Integer (1 byte) */
device::Bytes bytes_of(mrb_state * mrb, mrb_value val)
{
    switch(mrb_type(val))
    {
    case MRB_TT_STRING:  return device::from_hex(std::string(RSTRING_PTR(val), RSTRING_LEN(val)));
    case MRB_TT_INTEGER: return device::Bytes(1, static_cast<uint8_t>(mrb_integer(val)));
    case MRB_TT_ARRAY:
        {
            device::Bytes data;
            for(mrb_int idx = 0; idx < RARRAY_LEN(val); idx ++)
            {
                data.push_back(static_cast<uint8_t>(int_of(mrb_ary_ref(mrb, val, idx), "data")));
            }
            return data;
        }
    default:
        {
            BinaryControl * bin = get_bedit_ptr(val);
            if(nullptr != bin) { return device::Bytes(bin->ptr(), bin->ptr() + bin->size()); }
        }
        break;
    }
    throw std::invalid_argument("data is a hex String, a BinEdit or an Array of Integer");
}

/* the received data as a BinEdit */
mrb_value bedit_of(mrb_state * mrb, const device::Bytes & data)
{
    mrb_value hex = mrb_str_new_cstr(mrb, device::to_hex(data).c_str());
    return mrb_obj_new(mrb, mrb_class_get(mrb, "BinEdit"), 1, &hex);
}

/* ------------------------------------------------------------------------ Gpio */
mrb_value mrb_gpio_initialize(mrb_state * mrb, mrb_value self)
{
    mrb_value chip = mrb_nil_value();
    mrb_get_args(mrb, "|o", &chip);
    device_close<device::GpioChip>(mrb, self, &mrb_gpio_type);
    mrb_data_init(self, nullptr, &mrb_gpio_type);
    auto gpio = new device::GpioChip(text_of(mrb, chip));
    mrb_data_init(self, gpio, &mrb_gpio_type);
    return self;
}
mrb_value mrb_gpio_close(mrb_state * mrb, mrb_value self)
{
    device_close<device::GpioChip>(mrb, self, &mrb_gpio_type);
    return mrb_nil_value();
}
mrb_value mrb_gpio_chip(mrb_state * mrb, mrb_value self)
{
    return mrb_str_new_cstr(mrb, gpio_of(mrb, self)->path().c_str());
}
/* out(pin, value): value 0, 1, true or false */
mrb_value mrb_gpio_out(mrb_state * mrb, mrb_value self)
{
    mrb_int pin; mrb_value val;
    mrb_get_args(mrb, "io", &pin, &val);
    int level;
    if(mrb_integer_p(val)) { level = (0 != mrb_integer(val)); }
    else                   { level = mrb_test(val); }
    gpio_of(mrb, self)->set(static_cast<unsigned>(pin), level);
    return mrb_int_value(mrb, level);
}
/* read(pin) -> 0 or 1, read([pin, ...]) -> [0, 1, ...] */
mrb_value mrb_gpio_read(mrb_state * mrb, mrb_value self)
{
    mrb_value pins;
    mrb_get_args(mrb, "o", &pins);
    auto gpio = gpio_of(mrb, self);
    if(mrb_array_p(pins))
    {
        mrb_value list = mrb_ary_new(mrb);
        for(mrb_int idx = 0; idx < RARRAY_LEN(pins); idx ++)
        {
            auto pin = int_of(mrb_ary_ref(mrb, pins, idx), "pin");
            mrb_ary_push(mrb, list, mrb_int_value(mrb, gpio->get(static_cast<unsigned>(pin))));
        }
        return list;
    }
    return mrb_int_value(mrb, gpio->get(static_cast<unsigned>(int_of(pins, "pin"))));
}
/* input(pin, bias = nil): bias 'up', 'down' or 'off' */
mrb_value mrb_gpio_input(mrb_state * mrb, mrb_value self)
{
    mrb_int pin; mrb_value bias = mrb_nil_value();
    mrb_get_args(mrb, "i|o", &pin, &bias);
    gpio_of(mrb, self)->input(static_cast<unsigned>(pin), text_of(mrb, bias));
    return mrb_nil_value();
}
/* wait(pin, edge = 'both', timeout_ms = nil, bias = nil) -> ['rising' or 'falling', time_ns], nil: time out */
mrb_value mrb_gpio_wait(mrb_state * mrb, mrb_value self)
{
    mrb_int pin; mrb_value edge = mrb_nil_value(), timeout = mrb_nil_value(), bias = mrb_nil_value();
    mrb_get_args(mrb, "i|ooo", &pin, &edge, &timeout, &bias);
    std::string edge_name = (mrb_nil_p(edge) ? std::string("both") : text_of(mrb, edge));
    int timeout_ms = (mrb_nil_p(timeout) ? -1 : static_cast<int>(int_of(timeout, "timeout")));
    device::GpioEvent ev;
    if(!gpio_of(mrb, self)->wait(static_cast<unsigned>(pin), edge_name, timeout_ms, ev, text_of(mrb, bias))) { return mrb_nil_value(); }
    mrb_value list = mrb_ary_new(mrb);
    mrb_ary_push(mrb, list, mrb_str_new_cstr(mrb, ev.rising ? "rising" : "falling"));
    mrb_ary_push(mrb, list, mrb_int_value(mrb, static_cast<mrb_int>(ev.time_ns)));
    return list;
}
mrb_value mrb_gpio_release(mrb_state * mrb, mrb_value self)
{
    mrb_int pin;
    mrb_get_args(mrb, "i", &pin);
    gpio_of(mrb, self)->release(static_cast<unsigned>(pin));
    return mrb_nil_value();
}
/* Gpio.chips -> [[path, label, lines], ...] */
mrb_value mrb_gpio_chips(mrb_state * mrb, mrb_value self)
{
    mrb_value list = mrb_ary_new(mrb);
    for(auto & chip : device::GpioChip::chips())
    {
        mrb_value item = mrb_ary_new(mrb);
        mrb_ary_push(mrb, item, mrb_str_new_cstr(mrb, chip.path.c_str()));
        mrb_ary_push(mrb, item, mrb_str_new_cstr(mrb, chip.label.c_str()));
        mrb_ary_push(mrb, item, mrb_int_value(mrb, chip.lines));
        mrb_ary_push(mrb, list, item);
    }
    return list;
}
mrb_value mrb_gpio_header_chip(mrb_state * mrb, mrb_value self)
{
    return mrb_str_new_cstr(mrb, device::GpioChip::header_chip().c_str());
}

/* ------------------------------------------------------------------------ I2c */
mrb_sym i2c_address_sym(mrb_state * mrb) { return mrb_intern_lit(mrb, "@address"); }
int i2c_address(mrb_state * mrb, mrb_value self)
{
    mrb_value addr = mrb_iv_get(mrb, self, i2c_address_sym(mrb));
    if(!mrb_integer_p(addr)) { throw std::runtime_error("i2c: no address (I2c.new(bus, address) or address=)"); }
    return static_cast<int>(mrb_integer(addr));
}
/* I2c.new('/dev/i2c-1', 0x50), I2c.new('/dev/i2c-1,0x50'), I2c.new(1, 0x50) */
mrb_value mrb_i2c_initialize(mrb_state * mrb, mrb_value self)
{
    mrb_value bus, addr = mrb_nil_value();
    mrb_get_args(mrb, "o|o", &bus, &addr);
    device_close<device::I2cBus>(mrb, self, &mrb_i2c_type);
    mrb_data_init(self, nullptr, &mrb_i2c_type);
    std::string path; int address;
    device::I2cBus::parse(text_of(mrb, bus), path, address);
    if(!mrb_nil_p(addr)) { address = static_cast<int>(int_of(addr, "address")); }
    auto i2c = new device::I2cBus(path);
    mrb_data_init(self, i2c, &mrb_i2c_type);
    mrb_iv_set(mrb, self, i2c_address_sym(mrb), ((0 <= address) ? mrb_int_value(mrb, address) : mrb_nil_value()));
    return self;
}
mrb_value mrb_i2c_close(mrb_state * mrb, mrb_value self)
{
    device_close<device::I2cBus>(mrb, self, &mrb_i2c_type);
    return mrb_nil_value();
}
mrb_value mrb_i2c_bus(mrb_state * mrb, mrb_value self)
{
    return mrb_str_new_cstr(mrb, i2c_of(mrb, self)->path().c_str());
}
mrb_value mrb_i2c_address(mrb_state * mrb, mrb_value self)
{
    return mrb_iv_get(mrb, self, i2c_address_sym(mrb));
}
mrb_value mrb_i2c_set_address(mrb_state * mrb, mrb_value self)
{
    mrb_int addr;
    mrb_get_args(mrb, "i", &addr);
    mrb_iv_set(mrb, self, i2c_address_sym(mrb), mrb_int_value(mrb, addr));
    return mrb_int_value(mrb, addr);
}
/* write(data) -> size */
mrb_value mrb_i2c_write(mrb_state * mrb, mrb_value self)
{
    mrb_value val;
    mrb_get_args(mrb, "o", &val);
    auto data = bytes_of(mrb, val);
    i2c_of(mrb, self)->write(i2c_address(mrb, self), data);
    return mrb_int_value(mrb, static_cast<mrb_int>(data.size()));
}
/* read(size) -> BinEdit */
mrb_value mrb_i2c_read(mrb_state * mrb, mrb_value self)
{
    mrb_int size;
    mrb_get_args(mrb, "i", &size);
    return bedit_of(mrb, i2c_of(mrb, self)->read(i2c_address(mrb, self), static_cast<size_t>(size)));
}
/* transfer(data, size) -> BinEdit: write data, then read size bytes after a repeated start */
mrb_value mrb_i2c_transfer(mrb_state * mrb, mrb_value self)
{
    mrb_value val; mrb_int size;
    mrb_get_args(mrb, "oi", &val, &size);
    return bedit_of(mrb, i2c_of(mrb, self)->write_read(i2c_address(mrb, self), bytes_of(mrb, val), static_cast<size_t>(size)));
}
/* ack?(address = the address) -> true if the device answers */
mrb_value mrb_i2c_ack(mrb_state * mrb, mrb_value self)
{
    mrb_value addr = mrb_nil_value();
    mrb_get_args(mrb, "|o", &addr);
    int address = (mrb_nil_p(addr) ? i2c_address(mrb, self) : static_cast<int>(int_of(addr, "address")));
    return mrb_bool_value(i2c_of(mrb, self)->probe(address));
}
/* scan -> [address, ...] */
mrb_value mrb_i2c_scan(mrb_state * mrb, mrb_value self)
{
    mrb_value list = mrb_ary_new(mrb);
    for(auto addr : i2c_of(mrb, self)->scan()) { mrb_ary_push(mrb, list, mrb_int_value(mrb, addr)); }
    return list;
}

/* ------------------------------------------------------------------------ Spi */
/* Spi.new('/dev/spidev0.0', speed = 1000000, mode = 0), Spi.new('/dev/spidev0.0,1M,mode3') */
mrb_value mrb_spi_initialize(mrb_state * mrb, mrb_value self)
{
    mrb_value dev, spd = mrb_nil_value(), md = mrb_nil_value();
    mrb_get_args(mrb, "o|oo", &dev, &spd, &md);
    device_close<device::SpiDev>(mrb, self, &mrb_spi_type);
    mrb_data_init(self, nullptr, &mrb_spi_type);
    std::string path; uint32_t speed = 1000000; int mode = 0;
    device::SpiDev::parse(text_of(mrb, dev), path, speed, mode);
    if(mrb_string_p(spd))
    {
        if(!device::SpiDev::parse_speed(text_of(mrb, spd), speed)) { throw std::invalid_argument("Spi: speed is like 1000000, 500k or 10M: " + text_of(mrb, spd)); }
    }
    else if(!mrb_nil_p(spd)) { speed = static_cast<uint32_t>(int_of(spd, "speed")); }
    if(!mrb_nil_p(md))  { mode  = static_cast<int>(int_of(md, "mode")); }
    auto spi = new device::SpiDev(path, speed, mode);
    mrb_data_init(self, spi, &mrb_spi_type);
    return self;
}
mrb_value mrb_spi_close(mrb_state * mrb, mrb_value self)
{
    device_close<device::SpiDev>(mrb, self, &mrb_spi_type);
    return mrb_nil_value();
}
mrb_value mrb_spi_device(mrb_state * mrb, mrb_value self) { return mrb_str_new_cstr(mrb, spi_of(mrb, self)->path().c_str()); }
mrb_value mrb_spi_speed(mrb_state * mrb, mrb_value self)  { return mrb_int_value(mrb, spi_of(mrb, self)->speed()); }
mrb_value mrb_spi_mode(mrb_state * mrb, mrb_value self)   { return mrb_int_value(mrb, spi_of(mrb, self)->mode()); }
/* transfer(data) -> BinEdit: full duplex; transfer(data, size) -> BinEdit: send data, then read size bytes */
mrb_value mrb_spi_transfer(mrb_state * mrb, mrb_value self)
{
    mrb_value val; mrb_value size = mrb_nil_value();
    mrb_get_args(mrb, "o|o", &val, &size);
    auto spi = spi_of(mrb, self);
    if(mrb_nil_p(size)) { return bedit_of(mrb, spi->transfer(bytes_of(mrb, val))); }
    return bedit_of(mrb, spi->write_read(bytes_of(mrb, val), static_cast<size_t>(int_of(size, "size"))));
}

} /* namespace */

void embkit_init_device(mrb_state * mrb)
{
    struct RClass * gpio = mrb_define_class(mrb, "Gpio", mrb->object_class);
    MRB_SET_INSTANCE_TT(gpio, MRB_TT_CDATA);
    mrb_define_method(mrb,       gpio, "initialize",  mrb_guard<mrb_gpio_initialize>,  MRB_ARGS_OPT(1));
    mrb_define_method(mrb,       gpio, "close",       mrb_guard<mrb_gpio_close>,       MRB_ARGS_NONE());
    mrb_define_method(mrb,       gpio, "chip",        mrb_guard<mrb_gpio_chip>,        MRB_ARGS_NONE());
    mrb_define_method(mrb,       gpio, "out",         mrb_guard<mrb_gpio_out>,         MRB_ARGS_REQ(2));
    mrb_define_method(mrb,       gpio, "write",       mrb_guard<mrb_gpio_out>,         MRB_ARGS_REQ(2));
    mrb_define_method(mrb,       gpio, "read",        mrb_guard<mrb_gpio_read>,        MRB_ARGS_REQ(1));
    mrb_define_method(mrb,       gpio, "input",       mrb_guard<mrb_gpio_input>,       MRB_ARGS_ARG(1, 1));
    mrb_define_method(mrb,       gpio, "wait",        mrb_guard<mrb_gpio_wait>,        MRB_ARGS_ARG(1, 3));
    mrb_define_method(mrb,       gpio, "release",     mrb_guard<mrb_gpio_release>,     MRB_ARGS_REQ(1));
    mrb_define_class_method(mrb, gpio, "chips",       mrb_guard<mrb_gpio_chips>,       MRB_ARGS_NONE());
    mrb_define_class_method(mrb, gpio, "header_chip", mrb_guard<mrb_gpio_header_chip>, MRB_ARGS_NONE());

    struct RClass * i2c = mrb_define_class(mrb, "I2c", mrb->object_class);
    MRB_SET_INSTANCE_TT(i2c, MRB_TT_CDATA);
    mrb_define_method(mrb, i2c, "initialize", mrb_guard<mrb_i2c_initialize>,  MRB_ARGS_ARG(1, 1));
    mrb_define_method(mrb, i2c, "close",      mrb_guard<mrb_i2c_close>,       MRB_ARGS_NONE());
    mrb_define_method(mrb, i2c, "bus",        mrb_guard<mrb_i2c_bus>,         MRB_ARGS_NONE());
    mrb_define_method(mrb, i2c, "address",    mrb_guard<mrb_i2c_address>,     MRB_ARGS_NONE());
    mrb_define_method(mrb, i2c, "address=",   mrb_guard<mrb_i2c_set_address>, MRB_ARGS_REQ(1));
    mrb_define_method(mrb, i2c, "write",      mrb_guard<mrb_i2c_write>,       MRB_ARGS_REQ(1));
    mrb_define_method(mrb, i2c, "read",       mrb_guard<mrb_i2c_read>,        MRB_ARGS_REQ(1));
    mrb_define_method(mrb, i2c, "transfer",   mrb_guard<mrb_i2c_transfer>,    MRB_ARGS_REQ(2));
    mrb_define_method(mrb, i2c, "ack?",       mrb_guard<mrb_i2c_ack>,         MRB_ARGS_OPT(1));
    mrb_define_method(mrb, i2c, "scan",       mrb_guard<mrb_i2c_scan>,        MRB_ARGS_NONE());

    struct RClass * spi = mrb_define_class(mrb, "Spi", mrb->object_class);
    MRB_SET_INSTANCE_TT(spi, MRB_TT_CDATA);
    mrb_define_method(mrb, spi, "initialize", mrb_guard<mrb_spi_initialize>, MRB_ARGS_ARG(1, 2));
    mrb_define_method(mrb, spi, "close",      mrb_guard<mrb_spi_close>,      MRB_ARGS_NONE());
    mrb_define_method(mrb, spi, "device",     mrb_guard<mrb_spi_device>,     MRB_ARGS_NONE());
    mrb_define_method(mrb, spi, "speed",      mrb_guard<mrb_spi_speed>,      MRB_ARGS_NONE());
    mrb_define_method(mrb, spi, "mode",       mrb_guard<mrb_spi_mode>,       MRB_ARGS_NONE());
    mrb_define_method(mrb, spi, "transfer",   mrb_guard<mrb_spi_transfer>,   MRB_ARGS_ARG(1, 1));
}
