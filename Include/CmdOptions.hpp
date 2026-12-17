/**
 * Command line option parser (replacement of boost::program_options)
 *
 * @file   CmdOptions.hpp
 * @brief  small command line option parser
 * @author Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * Behaves like boost::program_options::parse_command_line() with the default style:
 *   - long options : --name, --name=value, --name value, unique prefix of a long name (--comli)
 *   - short options: -g value, -g30, grouped flags (-12)
 *   - "--" alone ends option parsing; "-" alone is a positional argument
 *   - options and positional arguments may be mixed
 * Errors are thrown as std::runtime_error with the same messages as boost.
 */

#ifndef __CmdOptions_hpp__
#define __CmdOptions_hpp__

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <map>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

class CmdOptions
{
public:
    enum ArgType
    {
        NoArg,      /* flag                        */
        String,     /* takes a string argument     */
        UInt        /* takes an unsigned int value */
    };

    class Value
    {
        friend class CmdOptions;
    protected:
        std::string str;
        ArgType     type;
    public:
        Value(void) : str(""), type(NoArg) { }
        template<typename T> T as(void) const;
    };

protected:
    struct Desc
    {
        std::string name;   /* long name                     */
        char        shrt;   /* short name ('\0' if none)     */
        ArgType     type;
        std::string help;
    };
    std::string                     caption;
    std::vector<Desc>               descs;
    std::map<std::string, Value>    values;
    std::vector<std::string>        args;

public:
    explicit CmdOptions(const std::string & caption) : caption(caption) { }

    /**
     * add option definition
     * @param names "long" or "long,s"
     */
    CmdOptions & add(const std::string & names, ArgType type, const std::string & help)
    {
        Desc d;
        auto pos = names.find(',');
        d.name = names.substr(0, pos);
        d.shrt = ((std::string::npos != pos) && (pos + 1 < names.size())) ? names[pos + 1] : '\0';
        d.type = type;
        d.help = help;
        descs.push_back(d);
        return *this;
    }

    /**
     * parse argv[first] .. argv[argc-1]
     * @param stop_at_arg true: the first positional argument and everything after it are
     *                    positional (options after it are left for a script or a sub command)
     */
    void parse(int argc, char * argv[], int first = 1, bool stop_at_arg = false)
    {
        bool terminated = false;
        for(int idx = first; idx < argc; idx ++)
        {
            std::string tok(argv[idx]);
            if(terminated || (tok.size() < 2) || ('-' != tok[0]))
            {   /* positional argument (includes "-") */
                args.push_back(tok);
                if(stop_at_arg) { terminated = true; }
                continue;
            }
            if("--" == tok)
            {
                terminated = true;
                continue;
            }
            if('-' == tok[1])
            {   /* long option */
                auto body = tok.substr(2);
                auto eq   = body.find('=');
                auto name = body.substr(0, eq);
                const Desc & d = findLong(name, tok);
                if(std::string::npos != eq)
                {
                    if(NoArg == d.type) { throw std::runtime_error("option '--" + d.name + "' does not take any arguments"); }
                    store(d, body.substr(eq + 1));
                }
                else if(NoArg == d.type)
                {
                    store(d, "");
                }
                else
                {
                    store(d, nextValue(d, argc, argv, idx));
                }
                continue;
            }
            /* short option(s) */
            for(size_t pos = 1; pos < tok.size(); pos ++)
            {
                const Desc * d = findShort(tok[pos]);
                if(nullptr == d) { throw std::runtime_error("unrecognised option '" + tok + "'"); }
                if(NoArg == d->type)
                {
                    store(*d, "");
                    continue;
                }
                if(pos + 1 < tok.size()) { store(*d, tok.substr(pos + 1));            }
                else                     { store(*d, nextValue(*d, argc, argv, idx)); }
                break;
            }
        }
    }

    /** set an option as if it were given on the command line (name: long name) */
    CmdOptions & set(const std::string & name, const std::string & val = "")
    {
        for(auto & d : descs)
        {
            if(d.name == name) { values.erase(name); store(d, val); return *this; }
        }
        throw std::runtime_error("unknown option '--" + name + "'");
    }

    /** add a positional argument */
    CmdOptions & push_arg(const std::string & arg)
    {
        args.push_back(arg);
        return *this;
    }

    std::size_t count(const std::string & name) const
    {
        return values.count(name);
    }

    const Value & operator [] (const std::string & name) const
    {
        auto it = values.find(name);
        if(values.end() == it) { throw std::runtime_error("option '--" + name + "' is not specified"); }
        return it->second;
    }

    const std::vector<std::string> & positional(void) const
    {
        return args;
    }

    friend std::ostream & operator << (std::ostream & out, const CmdOptions & opts)
    {
        std::vector<std::string> heads;
        std::size_t width = 0;
        for(auto & d : opts.descs)
        {
            std::string head;
            if('\0' != d.shrt) { head = std::string("-") + d.shrt + " [ --" + d.name + " ]"; }
            else               { head = "--" + d.name;                                       }
            if(NoArg != d.type) { head += " arg"; }
            if(width < head.size()) { width = head.size(); }
            heads.push_back(head);
        }
        out << opts.caption << ":" << std::endl;
        for(std::size_t idx = 0; idx < heads.size(); idx ++)
        {
            out << "  " << heads[idx] << std::string(width + 1 - heads[idx].size(), ' ') << opts.descs[idx].help << std::endl;
        }
        return out;
    }

protected:
    const Desc & findLong(const std::string & name, const std::string & tok) const
    {
        for(auto & d : descs)
        {
            if(d.name == name) { return d; }
        }
        std::vector<const Desc *> cand;
        for(auto & d : descs)
        {
            if((0 < name.size()) && (0 == d.name.compare(0, name.size(), name))) { cand.push_back(&d); }
        }
        if(1 == cand.size()) { return *(cand[0]); }
        if(0 == cand.size()) { throw std::runtime_error("unrecognised option '" + tok + "'"); }
        std::string msg = "option '--" + name + "' is ambiguous and matches ";
        for(std::size_t idx = 0; idx < cand.size(); idx ++)
        {
            if(0 < idx)
            {
                msg += (2 < cand.size() ? ", " : " ");
                if(idx + 1 == cand.size()) { msg += "and "; }
            }
            msg += "'--" + cand[idx]->name + "'";
        }
        throw std::runtime_error(msg);
    }

    const Desc * findShort(char c) const
    {
        for(auto & d : descs)
        {
            if(c == d.shrt) { return &d; }
        }
        return nullptr;
    }

    /* true if tok would be parsed as a known option */
    bool isOption(const std::string & tok) const
    {
        if((tok.size() < 2) || ('-' != tok[0]) || ("--" == tok)) { return false; }
        if('-' == tok[1])
        {
            try { findLong(tok.substr(2, tok.find('=') - 2), tok); return true; } catch(...) { return false; }
        }
        return (nullptr != findShort(tok[1]));
    }

    std::string nextValue(const Desc & d, int argc, char * argv[], int & idx) const
    {
        if((idx + 1 < argc) && !isOption(argv[idx + 1]))
        {
            idx ++;
            return std::string(argv[idx]);
        }
        throw std::runtime_error("the required argument for option '--" + d.name + "' is missing");
    }

    void store(const Desc & d, const std::string & val)
    {
        if(values.count(d.name)) { throw std::runtime_error("option '--" + d.name + "' cannot be specified more than once"); }
        if(UInt == d.type)
        {   /* same range as boost::lexical_cast<unsigned int> */
            const char * str = val.c_str();
            bool neg = ('-' == *str);
            if(neg || ('+' == *str)) { str ++; }
            char * end = nullptr;
            errno = 0;
            unsigned long long num = ('\0' == *str || ('0' > *str) || ('9' < *str)) ? 0 : std::strtoull(str, &end, 10);
            if((nullptr == end) || ('\0' != *end) || (0 != errno) || (UINT_MAX < num))
            {
                throw std::runtime_error("the argument ('" + val + "') for option '--" + d.name + "' is invalid");
            }
        }
        Value v;
        v.str  = val;
        v.type = d.type;
        values[d.name] = v;
    }
};

template<> inline std::string CmdOptions::Value::as<std::string>(void) const
{
    return str;
}

template<> inline unsigned int CmdOptions::Value::as<unsigned int>(void) const
{
    const char * p = str.c_str();
    bool neg = ('-' == *p);
    if(neg || ('+' == *p)) { p ++; }
    unsigned int num = static_cast<unsigned int>(std::strtoull(p, nullptr, 10));
    return (neg ? (0u - num) : num);
}

#endif
