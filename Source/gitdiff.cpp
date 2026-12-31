/**
 * embkit (smon)
 *
 * @file    gitdiff.cpp
 * @brief   ekit gitdiff: the diff of two git revisions as SVG files (one for each file)
 * @author  Shouji, Igarashi
 *
 * (c) 2026 Shouji, Igarashi.
 *
 * From gitlogdiff (libgit2, boost::program_options): the repository is now read by the
 * back end of each platform (gitdiff.hpp), and the text is converted with libiconv, which
 * is in the binary on every platform, so any encoding it knows can be given (-e).
 *
 * Output: diff.000.NAME.svg, diff.001.NAME.svg, ... in the output directory.
 * A is shown on the left and B on the right; the changed lines are marked:
 *   yellow / gray: changed in A / B,  green: only in A,  pink: only in B
 */

#include "gitdiff.hpp"
#include <iconv.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <list>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace gitdiff
{

namespace
{

/* ---------------------------------------------------------------- text */

/* convert from ENC to UTF-8: false if the data is not valid in ENC (or ENC is unknown) */
bool to_utf8(const std::string & enc, const std::string & in, std::string & out)
{
    iconv_t cd = iconv_open("UTF-8", enc.c_str());
    if((iconv_t)-1 == cd) { return false; }
    out.clear();
    char * src = const_cast<char *>(in.data());
    size_t src_len = in.size();
    std::vector<char> buff(in.size() * 2 + 64);
    bool ok = true;
    while(0 < src_len)
    {
        char * dst = buff.data();
        size_t dst_len = buff.size();
        size_t ret = iconv(cd, &src, &src_len, &dst, &dst_len);
        out.append(buff.data(), buff.size() - dst_len);
        if((size_t)-1 == ret)
        {
            if(E2BIG == errno) { continue; }
            ok = false;     /* EILSEQ: not this encoding, EINVAL: cut in a character */
            break;
        }
    }
    iconv_close(cd);
    return ok;
}

/* the encodings to try: known by libiconv? */
bool known_encoding(const std::string & enc)
{
    iconv_t cd = iconv_open("UTF-8", enc.c_str());
    if((iconv_t)-1 == cd) { return false; }
    iconv_close(cd);
    return true;
}

/* one line of a file: its text (UTF-8) */
std::vector<std::string> split_lines(const std::string & text)
{
    std::vector<std::string> lines;
    size_t pos = 0;
    while(pos < text.size())
    {
        auto end = text.find('\n', pos);
        if(std::string::npos == end) { end = text.size(); }
        auto line = text.substr(pos, end - pos);
        if(!line.empty() && ('\r' == line.back())) { line.pop_back(); }
        lines.push_back(line);
        pos = end + 1;
    }
    return lines;
}

/* the width of UTF-8 text on the screen: East Asian wide characters are 2 */
size_t display_width(const std::string & s)
{
    size_t width = 0;
    for(size_t idx = 0; idx < s.size(); )
    {
        unsigned char c = s[idx];
        uint32_t cp = c;
        size_t len = 1;
        if     (0xF0 == (c & 0xF8)) { cp = c & 0x07; len = 4; }
        else if(0xE0 == (c & 0xF0)) { cp = c & 0x0F; len = 3; }
        else if(0xC0 == (c & 0xE0)) { cp = c & 0x1F; len = 2; }
        for(size_t n = 1; (n < len) && ((idx + n) < s.size()); n ++) { cp = (cp << 6) | (s[idx + n] & 0x3F); }
        idx += len;
        bool wide = ((0x1100 <= cp) && (cp <= 0x115F))
                 || ((0x2E80 <= cp) && (cp <= 0x303E))
                 || ((0x3041 <= cp) && (cp <= 0x33FF))
                 || ((0x3400 <= cp) && (cp <= 0x4DBF))
                 || ((0x4E00 <= cp) && (cp <= 0x9FFF))
                 || ((0xA000 <= cp) && (cp <= 0xA4CF))
                 || ((0xAC00 <= cp) && (cp <= 0xD7A3))
                 || ((0xF900 <= cp) && (cp <= 0xFAFF))
                 || ((0xFE30 <= cp) && (cp <= 0xFE4F))
                 || ((0xFF00 <= cp) && (cp <= 0xFF60))
                 || ((0xFFE0 <= cp) && (cp <= 0xFFE6))
                 || ((0x1F300 <= cp) && (cp <= 0x1F64F))
                 || ((0x20000 <= cp) && (cp <= 0x3FFFD));
        width += (wide ? 2 : 1);
    }
    return width;
}

std::string strip_ansi(const std::string & input)
{
    static const std::regex ansi_regex(R"(\x1B\[[0-9;]*[A-Za-z]|\x1B\][^\x07]*\x07|\x1B[@-~])");
    return std::regex_replace(input, ansi_regex, "");
}

/* tabs to spaces (the column counts the screen width) */
std::string tab_to_space(const std::string & org, size_t tab)
{
    std::string str;
    size_t col = 0;
    for(size_t idx = 0; idx < org.size(); idx ++)
    {
        char c = org[idx];
        if('\t' == c)
        {
            size_t spaces = tab - (col % tab);
            str.append(spaces, ' ');
            col += spaces;
        }
        else
        {
            str.push_back(c);
            if(0x80 != (c & 0xC0)) { col ++; }  /* not a following byte of UTF-8 */
        }
    }
    return str;
}

std::string escape_svg(const std::string & input)
{
    std::string out;
    out.reserve(input.size() * 2);
    for(unsigned char c : input)
    {
        if     (' ' == c) { out += "&#160;"; }     /* NBSP: keeps the spaces */
        else if('&' == c) { out += "&amp;";  }
        else if('<' == c) { out += "&lt;";   }
        else if('>' == c) { out += "&gt;";   }
        else if(c < 0x20) { out += ' ';      }     /* control characters are not allowed in XML */
        else              { out += c;        }
    }
    return out;
}

/* ---------------------------------------------------------------- one file of the diff */
struct FileDiff
{
    std::string                 path;
    std::string                 a_rev, b_rev;
    bool                        a_has = false;  /* the revision has the file */
    bool                        b_has = false;
    std::string                 a_enc, b_enc;   /* "" if the file is binary or missing */
    std::string                 def_enc;        /* the first of -e */
    bool                        hex = false;    /* compare rows at the same byte offset */
    std::vector<Hunk>           hunk;
    std::vector<std::string>    a, b;           /* lines in UTF-8 */
};

/* the text of one side: the first encoding of the list that converts it */
std::string decode(const std::string & data, const std::vector<std::string> & encodings, std::vector<std::string> & lines)
{
    lines.clear();
    std::string text;
    for(auto & enc : encodings)
    {
        if(to_utf8(enc, data, text))
        {
            lines = split_lines(text);
            return enc;
        }
    }
    return "";
}

/* Only format the requested lines. A short last line has its ASCII in the same column. */
std::vector<std::string> hex_dump(const std::string & data, const Options & opts)
{
    static const char digits[] = "0123456789ABCDEF";
    std::vector<std::string> lines;
    size_t width = opts.hex_width;
    size_t first = (0 < opts.start) ? opts.start - 1 : 0;
    if(data.empty() || (first > (data.size() - 1) / width)) { return lines; }
    for(size_t pos = first * width; (pos < data.size()) && (lines.size() < opts.count); pos += width)
    {
        char offset[32];
        std::snprintf(offset, sizeof(offset), "%08zX  ", pos);
        std::string line(offset), ascii;
        size_t len = std::min(width, data.size() - pos);
        for(size_t i = 0; i < len; i ++)
        {
            unsigned char c = data[pos + i];
            line += digits[c >> 4];
            line += digits[c & 15];
            line += ' ';
            ascii += ((0x20 <= c) && (c <= 0x7E)) ? static_cast<char>(c) : '.';
        }
        line.append(3 * (width - len), ' ');
        lines.push_back(line + " |" + ascii + "|");
    }
    return lines;
}

/* ---------------------------------------------------------------- SVG */
class ToSVG
{
public:
    const Options &         opts;
    size_t                  width;
    size_t                  ratio;
    size_t                  fs;             /* font size */
    size_t                  line_start, line_max;
    size_t                  line_height;

    std::list<std::string>  a_tx, a_no, b_tx, b_no;
    size_t                  a_width = 0, b_width = 0;
    size_t                  an_width = 0, bn_width = 0;
    std::list<std::string>  output;

    explicit ToSVG(const Options & o)
      : opts(o), width(o.width), ratio(o.ratio), fs(o.font_size),
        line_start((0 < o.start) ? (o.start - 1) : 0), line_max(o.count), line_height(o.font_size + 2)
    {
    }

    /* Half an em per character clips the ASCII column of a dump in monospace fonts. */
    size_t hex_cell(size_t size) const { return (2 * size + 2) / 3; }

    std::string to_s(size_t no, const std::vector<std::string> & list)
    {
        char buff[32];
        if     (list.size() <  1000) { std::snprintf(buff, sizeof(buff), "%3zu ", no); }
        else if(list.size() < 10000) { std::snprintf(buff, sizeof(buff), "%4zu ", no); }
        else                         { std::snprintf(buff, sizeof(buff), "%5zu ", (no % 100000)); }
        return std::string(buff);
    }
    std::string g_head(const char * id, const char * fill = "black")
    {
        std::stringstream ss;
        ss << R"(    <g id=")" << id << R"(" xml:space="preserve" font-family=")" << escape_svg(opts.font) << R"(" font-size=")" << fs << R"(" fill=")" << fill << R"(">)";
        return ss.str();
    }
    std::string rect(size_t y, size_t w, size_t h, const char * fill)
    {
        std::stringstream ss;
        ss << R"(      <rect x="0" y=")" << y << R"(" width=")" << w << R"(" height=")" << h << R"(" stroke-width="2" fill=")" << fill << R"("/>)";
        return ss.str();
    }
    std::string text(size_t x, size_t y, const std::string & s, const char * fill = nullptr)
    {
        std::stringstream ss;
        ss << R"(      <text x=")" << x << R"(" y=")" << y << '"';
        if(nullptr != fill) { ss << R"( fill=")" << fill << '"'; }
        ss << '>' << escape_svg(s) << "</text>";
        return ss.str();
    }
    void mark(size_t y, size_t height, bool in_a, bool in_b)
    {
        a_tx.push_back(rect(y, a_width, height, !in_a ? "lightgray" : (in_b ? "yellow" : "greenyellow")));
        b_tx.push_back(rect(y, b_width, height, in_a ? "lightgray" : "lightpink"));
    }
    size_t convert_tx(FileDiff & info);
    void convert(FileDiff & info);
};

size_t ToSVG::convert_tx(FileDiff & info)
{
    struct Line
    {
        std::string hunk, a_no, b_no, a, b;
        size_t a_lines, b_lines;
    };
    std::vector<Line> disp;
    /* hex_dump already skipped the rows before line_start. */
    size_t first = info.hex ? 0 : line_start;
    size_t skipped = info.hex ? line_start : 0;
    /* the lines of a hunk: A and B side by side */
    auto put_hunk = [&](size_t h_idx, size_t & a_idx, size_t & b_idx)
    {
        auto & h = info.hunk[h_idx];
        size_t a_lines = static_cast<size_t>(h.a_lines), b_lines = static_cast<size_t>(h.b_lines);
        disp.push_back({ " " + h.head, "", "", "", "", a_lines, b_lines });
        size_t max = std::max(a_lines, b_lines);
        for(size_t cnt = 0; cnt < max; cnt ++)
        {
            Line line = { "", "", "", "", "", 0, 0 };
            if((cnt < a_lines) && (a_idx < info.a.size())) { line.a = info.a[a_idx]; line.a_no = to_s(a_idx + 1, info.a); a_idx ++; }
            if((cnt < b_lines) && (b_idx < info.b.size())) { line.b = info.b[b_idx]; line.b_no = to_s(b_idx + 1, info.b); b_idx ++; }
            disp.push_back(line);
        }
    };
    for(size_t h_idx = 0, a_idx = 0, b_idx = 0; (a_idx < info.a.size()) || (b_idx < info.b.size()); )
    {
        size_t no_a = a_idx + 1;
        if((h_idx < info.hunk.size()) && (no_a == static_cast<size_t>(info.hunk[h_idx].a_start)) && (0 < info.hunk[h_idx].a_lines))
        {
            put_hunk(h_idx, a_idx, b_idx);
            h_idx ++;
            continue;
        }
        if((h_idx < info.hunk.size()) && (0 == info.hunk[h_idx].a_start) && (0 == a_idx) && (0 == b_idx))
        {   /* lines only in B before the first line of A (or A is empty) */
            put_hunk(h_idx, a_idx, b_idx);
            h_idx ++;
            continue;
        }
        Line line = { "", "", "", "", "", 0, 0 };
        if(a_idx < info.a.size()) { line.a = info.a[a_idx]; line.a_no = to_s(skipped + a_idx + 1, info.a); a_idx ++; }
        if(b_idx < info.b.size()) { line.b = info.b[b_idx]; line.b_no = to_s(skipped + b_idx + 1, info.b); b_idx ++; }
        disp.push_back(line);

        if((h_idx < info.hunk.size()) && (no_a == static_cast<size_t>(info.hunk[h_idx].a_start)))
        {   /* lines only in B after this line */
            put_hunk(h_idx, a_idx, b_idx);
            h_idx ++;
        }
    }
    /* the widths of the columns */
    a_width  = 0; b_width  = 0;
    an_width = 0; bn_width = 0;
    for(size_t line = 0, lidx = first; (line < line_max) && (lidx < disp.size()); line ++, lidx ++)
    {
        if(disp[lidx].hunk.empty())
        {
            if(!disp[lidx].a_no.empty())
            {
                disp[lidx].a = tab_to_space(strip_ansi(disp[lidx].a), opts.tab);
                a_width  = std::max(a_width, display_width(disp[lidx].a));
                an_width = std::max(an_width, disp[lidx].a_no.size());
            }
            if(!disp[lidx].b_no.empty())
            {
                disp[lidx].b = tab_to_space(strip_ansi(disp[lidx].b), opts.tab);
                b_width  = std::max(b_width, display_width(disp[lidx].b));
                bn_width = std::max(bn_width, disp[lidx].b_no.size());
            }
        }
    }
    size_t cell = info.hex ? hex_cell(fs) : fs / 2;
    a_width *= cell; b_width *= cell;
    if(opts.line_no) { an_width *= cell; bn_width *= cell; }
    else             { an_width = 0;         bn_width = 0;         }
    if(!(width < (an_width + bn_width + (fs + 10))))
    {
        a_width = (width - (an_width + bn_width)) * ratio / 100;
        b_width = (width - (an_width + bn_width)) * (100 - ratio) / 100;
    }
    size_t line = 0;
    for(size_t lidx = first; (line < line_max) && (lidx < disp.size()); line ++, lidx ++)
    {
        size_t y = ((1 + line) * line_height) - 1;
        if(!disp[lidx].hunk.empty())
        {
            if(opts.line_no)
            {
                a_no.push_back(text(0, y, tab_to_space(strip_ansi("        " + disp[lidx].hunk), opts.tab), "darkblue"));
                y = (1 + line) * line_height;
            }
            else
            {
                y = line * line_height;
                line --;
            }
            size_t hi = std::max(disp[lidx].a_lines, disp[lidx].b_lines) * line_height;
            mark(y + 1, hi, 0 < disp[lidx].a_lines, 0 < disp[lidx].b_lines);
        }
        else
        {
            if(info.hex && (disp[lidx].a != disp[lidx].b))
            {
                mark(line * line_height + 1, line_height, !disp[lidx].a.empty(), !disp[lidx].b.empty());
            }
            if(!disp[lidx].a_no.empty())
            {
                a_tx.push_back(text(0, y, disp[lidx].a));
                a_no.push_back(text(0, y, disp[lidx].a_no));
            }
            if(!disp[lidx].b_no.empty())
            {
                b_tx.push_back(text(0, y, disp[lidx].b));
                b_no.push_back(text(0, y, disp[lidx].b_no));
            }
        }
    }
    a_tx.push_back("    </g>");
    b_tx.push_back("    </g>");
    a_no.push_back("    </g>");
    b_no.push_back("    </g>");

    size_t height = line * line_height;
    a_no.push_front(rect(0, info.hex ? an_width : to_s(0, info.a).size() * fs / 2, height, "white"));
    b_no.push_front(rect(0, info.hex ? bn_width : to_s(0, info.b).size() * fs / 2, height, "white"));
    a_tx.push_front(rect(0, a_width, height, "white"));
    b_tx.push_front(rect(0, b_width, height, "white"));
    a_tx.push_front(g_head("a_tx"));
    b_tx.push_front(g_head("b_tx"));
    a_no.push_front(g_head("a_no"));
    b_no.push_front(g_head("b_no"));
    return line;
}

void ToSVG::convert(FileDiff & info)
{
    size_t height   = 4 * line_height;
    size_t tx_lines = convert_tx(info);
    height += tx_lines * line_height;
    size_t y = 0;

    output.push_back("  <defs>");
    for(auto & s : a_tx) { output.push_back(s); }
    for(auto & s : b_tx) { output.push_back(s); }
    if(opts.line_no)
    {
        for(auto & s : a_no) { output.push_back(s); }
        for(auto & s : b_no) { output.push_back(s); }
    }
    if(opts.disp_no)
    {
        output.push_back(g_head("disp_no", "lightgray"));
        for(size_t line = line_start, cnt = 0; cnt < tx_lines; line ++, cnt ++)
        {
            char buff[32];
            std::snprintf(buff, sizeof(buff), "%7zu ", ((line + 1) % 10000000));
            output.push_back(text(0, ((1 + cnt) * line_height) - 1, buff));
        }
        output.push_back("    </g>");
    }
    output.push_back("  </defs>");
    output.push_back("   <g class=\"layer\">");
    size_t title_width = 0;
    if(opts.has_title)
    {
        size_t tfs = fs * 15 / 10;
        y = tfs + 1;
        {
            std::stringstream ss;
            ss << R"(     <g class="layer2" xml:space="preserve" font-family=")" << escape_svg(opts.font) << R"(" font-size=")" << tfs << R"(" fill="darkblue">)";
            output.push_back(ss.str());
        }
        /* TITLE PATH: A(ENC),B(ENC): an encoding that is not the first of -e is red */
        size_t col = 0;
        auto put = [&](const std::string & s, const char * fill)
        {
            output.push_back(" " + text(info.hex ? title_width : col * tfs / 2, y, s, fill));
            col += display_width(s);
            if(info.hex) { title_width = col * hex_cell(tfs); }
        };
        put(tab_to_space(strip_ansi(opts.title + info.path + ": " + info.a_rev + "("), opts.tab), nullptr);
        auto label = [](bool has, const std::string & enc) { return !has ? "none" : (enc.empty() ? "binary" : enc); };
        put(label(info.a_has, info.a_enc), (info.a_enc == info.def_enc) ? nullptr : "red");
        put(tab_to_space(strip_ansi("),"  + info.b_rev + "("), opts.tab), nullptr);
        put(label(info.b_has, info.b_enc), (info.b_enc == info.def_enc) ? nullptr : "red");
        put(")", nullptr);
        output.push_back("     </g>");
        y += line_height;
    }
    size_t dno_width = 0;
    if(opts.disp_no)
    {
        std::stringstream ss;
        ss << R"(     <use href="#disp_no" x="0" y=")" << y << R"(" />)";
        output.push_back(ss.str());
        dno_width = info.hex ? 8 * hex_cell(fs) : 8 * fs / 2;
    }
    auto use = [&](const char * id, size_t x)
    {
        std::stringstream ss;
        ss << R"(     <use href="#)" << id << R"(" x=")" << x << R"(" y=")" << y << R"(" />)";
        output.push_back(ss.str());
    };
    use("a_tx", dno_width + an_width);
    use("b_tx", dno_width + an_width + a_width + bn_width);
    if(opts.line_no)
    {
        use("a_no", dno_width);
        use("b_no", dno_width + an_width + a_width);
    }
    output.push_back("   </g>");
    output.push_back("</svg>");
    width = std::max(title_width, dno_width + an_width + a_width + bn_width + b_width);
    std::stringstream ss;
    ss << R"(<svg width=")" << width << R"(" height=")" << height << R"(" xmlns="http://www.w3.org/2000/svg">)";
    output.push_front(ss.str());
}

std::string base_name(const std::string & path)
{
    auto pos = path.find_last_of("/\\");
    return (std::string::npos == pos) ? path : path.substr(pos + 1);
}

} /* namespace */

int run(const Options & opts)
{
    if((0 == opts.hex_width) || (256 < opts.hex_width)) { throw std::runtime_error("hex-width must be 1 to 256"); }
    for(auto & enc : opts.encodings)
    {
        if(!known_encoding(enc)) { throw std::runtime_error("unknown encoding: " + enc); }
    }
    std::vector<std::regex> filters;
    for(auto & f : opts.filters) { filters.emplace_back(f); }
    auto repo = Repository::open(opts.repo, opts.a, opts.b);
    if(!opts.list) { std::filesystem::create_directories(std::filesystem::u8path(opts.out_dir)); }
    size_t idx = 0;
    for(auto & path : repo->files())
    {
        bool match = filters.empty();
        for(auto & reg : filters)
        {
            if(std::regex_search(path, reg)) { match = true; break; }
        }
        if(!match) { continue; }
        if(opts.list)
        {
            std::cout << path << std::endl;
            continue;
        }
        FileDiff info;
        info.path    = path;
        info.a_rev   = opts.a;
        info.b_rev   = opts.b;
        info.def_enc = opts.encodings.front();
        std::string a, b;
        info.a_has = repo->content(true,  path, a);
        info.b_has = repo->content(false, path, b);
        info.hex = opts.hex || (std::string::npos != a.find('\0')) || (std::string::npos != b.find('\0'));
        if(info.hex)
        {
            /* The back ends do not give text hunks for a binary file. Dump both sides,
               even if only one of them has a NUL, to keep the byte offsets aligned. */
            if(info.a_has) { info.a = hex_dump(a, opts); }
            if(info.b_has) { info.b = hex_dump(b, opts); }
        }
        else
        {
            info.hunk = repo->hunks(path);
            if(info.a_has) { info.a_enc = decode(a, opts.encodings, info.a); }
            if(info.b_has) { info.b_enc = decode(b, opts.encodings, info.b); }
        }
        ToSVG svg(opts);
        svg.convert(info);
        char name[32];
        std::snprintf(name, sizeof(name), "diff.%03zu.", idx);
        auto out = std::filesystem::u8path(opts.out_dir) / std::filesystem::u8path(name + base_name(path) + ".svg");
        std::ofstream ofs(out, std::ios::binary);
        if(!ofs.is_open()) { throw std::runtime_error("cannot write: " + out.u8string()); }
        for(auto & s : svg.output) { ofs << s << '\n'; }
        std::cout << path << " -> " << out.u8string() << std::endl;
        idx ++;
    }
    return 0;
}

std::string library_versions(void)
{
    char buff[64];
    std::snprintf(buff, sizeof(buff), "    libiconv Revision %d.%d\n", (_LIBICONV_VERSION >> 8), (_LIBICONV_VERSION & 0xFF));
    return backend_library() + std::string(buff);
}

} /* namespace gitdiff */
